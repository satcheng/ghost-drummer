#include <juce_audio_formats/juce_audio_formats.h>
#include "analysis/AudioFile.h"

namespace
{
// WAV en memoria con un seno de 220 Hz en todos los canales
std::unique_ptr<juce::AudioFormatReader> wavReader (double rate, int channels, double seconds, juce::MemoryBlock& storage)
{
    juce::AudioBuffer<float> b (channels, (int) (rate * seconds));
    for (int ch = 0; ch < channels; ++ch)
        for (int i = 0; i < b.getNumSamples(); ++i)
            b.setSample (ch, i, 0.5f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * i / rate));

    juce::WavAudioFormat format;
    {
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::MemoryOutputStream> (storage, false);
        auto w = format.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (rate)
                                                     .withNumChannels (channels).withBitsPerSample (24));
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }
    return std::unique_ptr<juce::AudioFormatReader> (format.createReaderFor (new juce::MemoryInputStream (storage, false), true));
}

// Fichero que dice durar mucho (no hace falta escribir horas de audio para probar el límite)
struct LongReader : juce::AudioFormatReader
{
    LongReader() : juce::AudioFormatReader (nullptr, "Long")
    {
        sampleRate = 44100.0;
        numChannels = 2;
        bitsPerSample = 16;
        lengthInSamples = (juce::int64) (21.0 * 60.0 * sampleRate);
    }
    bool readSamples (int* const*, int, int, juce::int64, int) override { return true; }
};
} // namespace

class AudioFileTests : public juce::UnitTest
{
public:
    AudioFileTests() : juce::UnitTest ("Lectura de la toma", "GhostDrummer") {}

    void runTest() override
    {
        beginTest ("A 192 kHz se analiza a 48 kHz, con la misma duración y nivel");
        {
            juce::MemoryBlock storage;
            auto r = wavReader (192000.0, 2, 1.0, storage);
            expect (r != nullptr);
            juce::String error;
            auto mono = analysis::readMono (*r, error);
            expect (mono.has_value(), error);
            if (mono)
            {
                expectEquals (mono->sampleRate, 48000.0);
                expectEquals (mono->samples.getNumSamples(), 48000);
                expectWithinAbsoluteError (mono->samples.getMagnitude (0, 0, 48000), 0.5f, 0.02f);
            }
        }

        beginTest ("A 44,1 kHz se queda como está");
        {
            juce::MemoryBlock storage;
            auto r = wavReader (44100.0, 1, 0.5, storage);
            juce::String error;
            auto mono = analysis::readMono (*r, error);
            expect (mono.has_value() && mono->sampleRate == 44100.0 && mono->samples.getNumSamples() == 22050);
        }

        beginTest ("Demasiados canales no se analizan");
        {
            juce::MemoryBlock storage;
            auto r = wavReader (44100.0, 12, 0.1, storage);
            juce::String error;
            expect (! analysis::readMono (*r, error).has_value());
            expect (error.isNotEmpty());
        }

        beginTest ("Más de 20 minutos no se analizan (sin reservar memoria)");
        {
            LongReader r;
            juce::String error;
            expect (! analysis::readMono (r, error).has_value());
            expect (error.contains ("20"));
        }

        beginTest ("Cancelar a mitad devuelve nada y sin error");
        {
            juce::MemoryBlock storage;
            auto r = wavReader (44100.0, 1, 1.0, storage);
            juce::String error;
            expect (! analysis::readMono (*r, error, [] { return true; }).has_value());
            expect (error.isEmpty());
        }
    }
};

static AudioFileTests audioFileTests;
