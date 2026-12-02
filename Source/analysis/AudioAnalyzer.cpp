#include "AudioAnalyzer.h"
#include <juce_dsp/juce_dsp.h>

namespace analysis
{
namespace
{
constexpr int fftOrder = 10;              // 1024 muestras: ~23 ms, buena resolución temporal
constexpr int fftSize = 1 << fftOrder;
constexpr int hop = 256;
constexpr int numBands = 8;

float percentile (std::vector<float> v, float p)
{
    if (v.empty())
        return 0.0f;
    const auto k = (size_t) juce::jlimit (0, (int) v.size() - 1, (int) (p * (float) (v.size() - 1)));
    std::nth_element (v.begin(), v.begin() + (long) k, v.end());
    return v[k];
}

// Resta la media local y deja solo lo que sobresale: marca ataques, no niveles
std::vector<float> sharpen (const std::vector<float>& x, int radius)
{
    std::vector<float> out (x.size());
    double sum = 0.0;
    int count = 0, lo = 0, hi = -1;
    for (int i = 0; i < (int) x.size(); ++i)
    {
        while (hi < juce::jmin ((int) x.size() - 1, i + radius)) { sum += x[(size_t) ++hi]; ++count; }
        while (lo < i - radius) { sum -= x[(size_t) lo++]; --count; }
        out[(size_t) i] = juce::jmax (0.0f, x[(size_t) i] - (float) (sum / juce::jmax (1, count)));
    }
    return out;
}

void normalise (std::vector<float>& v, float p)
{
    const float ref = percentile (v, p);
    if (ref <= 1.0e-9f)
        return;
    for (auto& x : v)
        x = juce::jmin (1.0f, x / ref);
}
} // namespace

SongAnalysis analyze (const juce::AudioBuffer<float>& audio, double sampleRate, const Options& opt)
{
    SongAnalysis a;
    a.bpm = opt.bpm;
    a.beatsPerBar = opt.beatsPerBar;
    const int len = audio.getNumSamples();
    a.durationSeconds = len / sampleRate;

    const double secondsPerBeat = 60.0 / opt.bpm;
    const double secondsPerBar = secondsPerBeat * opt.beatsPerBar;
    a.numBars = (int) std::ceil (a.durationSeconds / secondsPerBar - 0.05); // un último compás casi vacío no cuenta
    if (len < fftSize || a.numBars <= 0)
        return {};

    // Mezcla a mono
    std::vector<float> mono ((size_t) len, 0.0f);
    for (int ch = 0; ch < audio.getNumChannels(); ++ch)
    {
        const float* x = audio.getReadPointer (ch);
        for (int i = 0; i < len; ++i)
            mono[(size_t) i] += x[i] / (float) audio.getNumChannels();
    }

    // ---- Espectro por tramas: flux total, flux de graves, bandas y croma ----
    juce::dsp::FFT fft (fftOrder);
    juce::dsp::WindowingFunction<float> window ((size_t) fftSize, juce::dsp::WindowingFunction<float>::hann, false);
    const int numFrames = 1 + (len - fftSize) / hop;
    const double binHz = sampleRate / fftSize;
    const int lowBins = juce::jmax (2, (int) (150.0 / binHz));

    // Bandas logarítmicas de 60 Hz a 12 kHz
    std::array<int, numBands + 1> bandEdges {};
    for (int b = 0; b <= numBands; ++b)
        bandEdges[(size_t) b] = juce::jlimit (1, fftSize / 2, (int) (60.0 * std::pow (200.0, b / (double) numBands) / binHz));

    // Clase de altura de cada bin entre 80 Hz y 4 kHz (-1 fuera)
    std::vector<int> pitchClass ((size_t) fftSize / 2, -1);
    for (int k = 1; k < fftSize / 2; ++k)
    {
        const double f = k * binHz;
        if (f >= 80.0 && f <= 4000.0)
            pitchClass[(size_t) k] = ((int) std::lround (12.0 * std::log2 (f / 440.0)) + 69 + 1200) % 12;
    }

    std::vector<float> flux ((size_t) numFrames), lowFlux ((size_t) numFrames);
    std::vector<std::array<float, numBarFeatures>> frameFeat ((size_t) numFrames);
    std::vector<float> buf ((size_t) fftSize * 2), prev ((size_t) fftSize / 2, 0.0f), prevMag ((size_t) fftSize / 2, 0.0f);

    for (int f = 0; f < numFrames; ++f)
    {
        if ((f & 255) == 0 && opt.shouldCancel && opt.shouldCancel())
            return {};

        std::fill (buf.begin(), buf.end(), 0.0f);
        std::copy_n (mono.begin() + (long) f * hop, fftSize, buf.begin());
        window.multiplyWithWindowingTable (buf.data(), (size_t) fftSize);
        fft.performFrequencyOnlyForwardTransform (buf.data());

        float sum = 0.0f, low = 0.0f;
        auto& feat = frameFeat[(size_t) f];
        feat.fill (0.0f);
        for (int k = 1; k < fftSize / 2; ++k)
        {
            const float mag = buf[(size_t) k];
            const float l = std::log1p (100.0f * mag);
            const float d = juce::jmax (0.0f, l - prev[(size_t) k]);
            prev[(size_t) k] = l;
            sum += d;
            // Graves sin compresión logarítmica: solo cuentan los ataques con energía real
            if (k < lowBins)
                low += juce::jmax (0.0f, mag - prevMag[(size_t) k]);
            prevMag[(size_t) k] = mag;
            if (pitchClass[(size_t) k] >= 0)
                feat[(size_t) pitchClass[(size_t) k]] += mag;
        }
        for (int b = 0; b < numBands; ++b)
        {
            float e = 0.0f;
            for (int k = bandEdges[(size_t) b]; k < bandEdges[(size_t) b + 1]; ++k)
                e += buf[(size_t) k] * buf[(size_t) k];
            feat[(size_t) (12 + b)] = std::log10 (1.0e-9f + e);
        }
        flux[(size_t) f] = f == 0 ? 0.0f : sum;
        lowFlux[(size_t) f] = f == 0 ? 0.0f : low;
    }

    // Ataques: lo que sobresale de la media de ~150 ms, normalizado a la canción
    const int radius = juce::jmax (2, (int) (0.075 * sampleRate / hop));
    auto onset = sharpen (flux, radius);
    auto lowOnset = sharpen (lowFlux, radius);
    normalise (onset, 0.98f);
    normalise (lowOnset, 0.98f);

    const int steps = a.numBars * a.stepsPerBar();
    const double stepSeconds = secondsPerBeat / stepsPerBeat;
    const double frameCentre = 0.5 * fftSize / sampleRate; // la trama f mira alrededor de f*hop + N/2

    // ---- Desfase de la toma respecto al clic ----
    // Mucha gente toca (o graba, por latencia) un poco por delante o por detrás del
    // clic. Se busca el desplazamiento de la rejilla que mejor cae sobre los ataques:
    // el batería toca ahí y los acentos se leen ahí.
    {
        auto onsetAt = [&] (double t)
        {
            const double pos = (t - frameCentre) * sampleRate / hop;
            const int f = (int) std::floor (pos);
            if (f < 0 || f + 1 >= numFrames)
                return 0.0f;
            const float frac = (float) (pos - f);
            return onset[(size_t) f] + frac * (onset[(size_t) f + 1] - onset[(size_t) f]);
        };
        const int maxMs = (int) (1000.0 * juce::jmin (0.06, 0.4 * stepSeconds));
        std::vector<double> score ((size_t) (2 * maxMs + 1), 0.0);
        for (int ms = -maxMs; ms <= maxMs; ++ms)
            for (int s = 0; s < steps; ++s)
                score[(size_t) (ms + maxMs)] += onsetAt (s * stepSeconds + ms / 1000.0);

        // Suavizado de ±3 ms y máximo; si no hay un máximo claro (toma sin ritmo), sin desfase
        int bestMs = 0;
        double best = -1.0, lowest = 1.0e30;
        for (int i = 0; i < (int) score.size(); ++i)
        {
            double sum = 0.0;
            int n = 0;
            for (int j = juce::jmax (0, i - 3); j <= juce::jmin ((int) score.size() - 1, i + 3); ++j, ++n)
                sum += score[(size_t) j];
            sum /= n;
            lowest = juce::jmin (lowest, sum);
            if (sum > best)
                best = sum, bestMs = i - maxMs;
        }
        a.timingOffsetMs = best > 1.1 * lowest ? (float) bestMs : 0.0f;
    }
    const double offsetSeconds = a.timingOffsetMs / 1000.0;

    // ---- Semicorcheas: el ataque más fuerte cerca de cada posición ----
    const double tolerance = juce::jmin (0.035, 0.4 * stepSeconds);
    a.stepAccent.assign ((size_t) steps, 0.0f);
    a.stepLow.assign ((size_t) steps, 0.0f);
    for (int s = 0; s < steps; ++s)
    {
        const double t = s * stepSeconds + offsetSeconds;
        const int f0 = juce::jmax (1, (int) std::floor ((t - tolerance - frameCentre) * sampleRate / hop));
        const int f1 = juce::jmin (numFrames - 1, (int) std::ceil ((t + tolerance - frameCentre) * sampleRate / hop));
        for (int f = f0; f <= f1; ++f)
        {
            a.stepAccent[(size_t) s] = juce::jmax (a.stepAccent[(size_t) s], onset[(size_t) f]);
            a.stepLow[(size_t) s] = juce::jmax (a.stepLow[(size_t) s], lowOnset[(size_t) f]);
        }
    }

    // ---- Por compás: nivel, energía relativa, rasgos y onda ----
    a.barLevelDb.assign ((size_t) a.numBars, -100.0f);
    a.barFeatures.assign ((size_t) a.numBars, {});
    a.wave.assign ((size_t) (a.numBars * wavePointsPerBar), 0.0f);
    for (int bar = 0; bar < a.numBars; ++bar)
    {
        const int s0 = juce::jmin (len, (int) (bar * secondsPerBar * sampleRate));
        const int s1 = juce::jmin (len, (int) ((bar + 1) * secondsPerBar * sampleRate));
        double sq = 0.0;
        for (int i = s0; i < s1; ++i)
            sq += (double) mono[(size_t) i] * mono[(size_t) i];
        if (s1 > s0)
            a.barLevelDb[(size_t) bar] = (float) juce::Decibels::gainToDecibels (std::sqrt (sq / (s1 - s0)), -100.0);

        const int pointLen = juce::jmax (1, (s1 - s0) / wavePointsPerBar);
        for (int p = 0; p < wavePointsPerBar; ++p)
        {
            float peak = 0.0f;
            for (int i = s0 + p * pointLen; i < juce::jmin (s1, s0 + (p + 1) * pointLen); ++i)
                peak = juce::jmax (peak, std::abs (mono[(size_t) i]));
            a.wave[(size_t) (bar * wavePointsPerBar + p)] = peak;
        }

        const int f0 = s0 / hop, f1 = juce::jmin (numFrames, s1 / hop);
        auto& feat = a.barFeatures[(size_t) bar];
        for (int f = f0; f < f1; ++f)
            for (int k = 0; k < numBarFeatures; ++k)
                feat[(size_t) k] += frameFeat[(size_t) f][(size_t) k] / (float) juce::jmax (1, f1 - f0);

        // Croma normalizado (lo que importa es el reparto entre notas, no el volumen)
        float norm = 0.0f;
        for (int k = 0; k < 12; ++k)
            norm += feat[(size_t) k] * feat[(size_t) k];
        norm = std::sqrt (norm);
        for (int k = 0; k < 12; ++k)
            feat[(size_t) k] = norm > 0.0f ? feat[(size_t) k] / norm : 0.0f;
    }

    const float wavePeak = *std::max_element (a.wave.begin(), a.wave.end());
    if (wavePeak > 0.0f)
        for (auto& w : a.wave)
            w /= wavePeak;

    // Energía relativa: del compás más flojo con sonido (percentil 5) al más fuerte
    std::vector<float> audible;
    for (auto db : a.barLevelDb)
        if (db > -50.0f)
            audible.push_back (db);
    const float lo = percentile (audible, 0.05f), hi = percentile (audible, 1.0f);
    a.barEnergy.resize ((size_t) a.numBars);
    for (int bar = 0; bar < a.numBars; ++bar)
    {
        const float db = a.barLevelDb[(size_t) bar];
        a.barEnergy[(size_t) bar] = db <= -50.0f ? 0.0f
                                  : hi - lo < 1.0f ? 0.6f
                                  : juce::jlimit (0.05f, 1.0f, 0.1f + 0.9f * (db - lo) / (hi - lo));
    }
    return a;
}
} // namespace analysis
