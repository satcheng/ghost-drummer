#pragma once
#include <juce_audio_basics/juce_audio_basics.h>

// Canciones sintéticas para los tests: acordes sostenidos (para la estructura)
// y golpes graves en posiciones conocidas (para los acentos).
namespace synth
{
struct Part
{
    int bars;
    std::vector<int> chordMidiNotes; // acorde sostenido
    float level;                     // 0..1
    std::vector<int> thumpSteps;     // semicorcheas (0..15) con golpe grave en cada compás
};

// offsetSeconds desplaza los golpes respecto al clic (negativo: por delante)
inline juce::AudioBuffer<float> render (const std::vector<Part>& parts, double bpm, double sampleRate, double offsetSeconds = 0.0)
{
    const double barSeconds = 4.0 * 60.0 / bpm;
    int totalBars = 0;
    for (auto& p : parts)
        totalBars += p.bars;

    juce::AudioBuffer<float> out (1, (int) (totalBars * barSeconds * sampleRate));
    out.clear();
    auto* x = out.getWritePointer (0);
    juce::Random rng (42);

    int bar0 = 0;
    for (auto& p : parts)
    {
        const int s0 = (int) (bar0 * barSeconds * sampleRate);
        const int s1 = (int) ((bar0 + p.bars) * barSeconds * sampleRate);
        for (int i = s0; i < s1; ++i)
        {
            const double t = i / sampleRate;
            float v = 0.0f;
            for (auto n : p.chordMidiNotes)
                v += (float) std::sin (2.0 * juce::MathConstants<double>::pi * juce::MidiMessage::getMidiNoteInHertz (n) * t);
            x[i] += 0.12f * p.level * v;
        }

        // Golpe grave: seno de 60 Hz con caída rápida y algo de ruido al inicio
        for (int b = 0; b < p.bars; ++b)
            for (auto step : p.thumpSteps)
            {
                const int start = juce::jmax (0, (int) (((bar0 + b) * barSeconds + step * barSeconds / 16.0 + offsetSeconds) * sampleRate));
                for (int i = 0; i < (int) (0.15 * sampleRate) && start + i < out.getNumSamples(); ++i)
                {
                    const double t = i / sampleRate;
                    const float env = (float) std::exp (-t * 30.0);
                    const float noise = i < 200 ? 0.3f * (rng.nextFloat() * 2.0f - 1.0f) : 0.0f;
                    x[start + i] += 0.6f * p.level * env * ((float) std::sin (2.0 * juce::MathConstants<double>::pi * 60.0 * t) + noise);
                }
            }
        bar0 += p.bars;
    }
    return out;
}
} // namespace synth
