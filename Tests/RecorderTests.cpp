#include "SyntheticSong.h"
#include "listen/TakeRecorder.h"
#include "analysis/AudioAnalyzer.h"
#include "analysis/Structure.h"

namespace
{
// Pasa el audio por la grabadora en bloques, como lo haría el host, desde la muestra firstSample
void play (TakeRecorder& rec, const juce::AudioBuffer<float>& audio, double bpm, int firstSample = 0, int block = 512)
{
    for (int pos = firstSample; pos < audio.getNumSamples(); pos += block)
    {
        const int n = juce::jmin (block, audio.getNumSamples() - pos);
        juce::AudioBuffer<float> chunk (const_cast<float* const*> (audio.getArrayOfReadPointers()), audio.getNumChannels(), pos, n);
        rec.write (chunk, pos, bpm);
    }
}

std::vector<int> sectionStarts (const juce::AudioBuffer<float>& audio, double rate, double bpm)
{
    analysis::Options opt;
    opt.bpm = bpm;
    auto a = analysis::analyze (audio, rate, opt);
    structure::detectSections (a);
    std::vector<int> starts;
    for (auto& s : a.sections)
        starts.push_back (s.firstBar);
    return starts;
}
} // namespace

class RecorderTests : public juce::UnitTest
{
public:
    RecorderTests() : juce::UnitTest ("Escuchar por sidechain", "GhostDrummer") {}

    void runTest() override
    {
        const std::vector<int> chordA { 60, 64, 67 }, chordB { 57, 62, 65, 69 };
        const std::vector<synth::Part> parts {
            { 8, chordA, 0.4f, { 0, 8 } }, { 8, chordB, 1.0f, { 0, 6, 8, 14 } },
            { 8, chordA, 0.4f, { 0, 8 } }, { 8, chordB, 1.0f, { 0, 6, 8, 14 } },
        };

        for (double hostRate : { 44100.0, 48000.0, 96000.0 })
        {
            beginTest ("Lo grabado se analiza igual que el fichero, a " + juce::String (hostRate / 1000.0, 1) + " kHz");
            const auto song = synth::render (parts, 120.0, hostRate);
            TakeRecorder rec;
            rec.prepare (hostRate);
            play (rec, song, 120.0);
            const auto take = rec.copy();
            expect (take.sampleRate >= 22050.0 && take.sampleRate <= 24000.0, "entre 22 y 24 kHz");
            expectWithinAbsoluteError (take.samples.getNumSamples() / take.sampleRate, song.getNumSamples() / hostRate, 0.001);
            expectEquals (take.bpm, 120.0);
            expect (rec.heardSignal());
            const auto expected = sectionStarts (song, hostRate, 120.0);
            const auto got = sectionStarts (take.samples, take.sampleRate, 120.0);
            expect (got == expected, "mismas secciones");

            // Los acentos siguen en su semicorchea tras bajar la frecuencia
            analysis::Options opt;
            opt.bpm = 120.0;
            auto a = analysis::analyze (take.samples, take.sampleRate, opt);
            expectGreaterThan (a.stepLow[(size_t) (10 * 16 + 6)], 0.5f);
            expectLessThan (a.stepLow[(size_t) (10 * 16 + 5)], 0.2f);
        }

        const double rate = 44100.0;
        const auto song = synth::render (parts, 120.0, rate);
        const int barSamples = (int) (2.0 * rate); // 4/4 a 120 BPM

        beginTest ("Empezar a mitad de canción deja lo anterior en silencio, en su sitio");
        {
            TakeRecorder rec;
            rec.prepare (rate);
            play (rec, song, 120.0, 8 * barSamples);
            const auto take = rec.copy();
            expectWithinAbsoluteError (take.samples.getNumSamples() / take.sampleRate, song.getNumSamples() / rate, 0.001);
            const int bar8 = (int) (8 * 2.0 * take.sampleRate);
            expectEquals (take.samples.getMagnitude (0, 0, bar8 - 10), 0.0f);
            expectGreaterThan (take.samples.getMagnitude (0, bar8 + 100, 1000), 0.01f);
        }

        beginTest ("Volver a pasar un trozo lo sobrescribe, no lo suma");
        {
            TakeRecorder rec;
            rec.prepare (rate);
            play (rec, song, 120.0);
            const float before = rec.copy().samples.getMagnitude (0, 0, 20000);
            play (rec, song, 120.0);
            expectWithinAbsoluteError (rec.copy().samples.getMagnitude (0, 0, 20000), before, 1.0e-6f);
        }

        beginTest ("Otro tempo empieza de cero");
        {
            TakeRecorder rec;
            rec.prepare (rate);
            play (rec, song, 120.0);
            juce::AudioBuffer<float> chunk (1, 512);
            chunk.clear();
            rec.write (chunk, 0, 100.0);
            const auto take = rec.copy();
            expectEquals (take.bpm, 100.0);
            expectLessThan (take.samples.getNumSamples(), 600);
            expect (! rec.heardSignal());
        }

        beginTest ("Más allá de 10 minutos no escribe fuera, y lo raro se ignora");
        {
            TakeRecorder rec;
            rec.prepare (rate);
            juce::AudioBuffer<float> chunk (2, 512);
            chunk.clear();
            chunk.setSample (0, 3, 0.5f);
            rec.write (chunk, (int64_t) (TakeRecorder::maxSeconds * rate) - 100, 120.0);
            rec.write (chunk, (int64_t) 1 << 40, 120.0);
            rec.write (chunk, -512, 120.0);
            rec.write (chunk, 0, std::numeric_limits<double>::quiet_NaN());
            expectLessOrEqual (rec.recordedSeconds(), TakeRecorder::maxSeconds + 0.001);
        }

        beginTest ("Borrar");
        {
            TakeRecorder rec;
            rec.prepare (rate);
            play (rec, song, 120.0);
            const int before = rec.generation();
            rec.clear();
            expectEquals (rec.copy().samples.getNumSamples(), 0);
            expect (rec.generation() != before);
        }
    }
};

static RecorderTests recorderTests;
