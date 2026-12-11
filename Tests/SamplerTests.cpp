#include "sampler/DrumSampler.h"

class SamplerTests : public juce::UnitTest
{
public:
    SamplerTests() : juce::UnitTest ("Sampler", "GhostDrummer") {}

    void runTest() override
    {
        const auto kitDir = juce::File (DG_RESOURCES_DIR).getChildFile ("kit");
        auto sampler = std::make_unique<DrumSampler>();
        auto missing = sampler->loadKit ([&] (const juce::String& name) -> std::unique_ptr<juce::InputStream>
        {
            auto f = kitDir.getChildFile (name);
            return f.existsAsFile() ? f.createInputStream() : nullptr;
        });

        beginTest ("El kit carga todas las piezas");
        expect (missing.isEmpty(), missing.joinIntoString (", "));
        sampler->prepare (44100.0);

        beginTest ("Capas que crecen y variantes igual de fuertes");
        {
            // Volumen del ataque (primeros 30 ms) de cada sample, en dB
            juce::FlacAudioFormat flac;
            for (auto& piece : kit::pieces)
            {
                float previous = -200.0f;
                for (int l = 1; l <= kit::maxLayers; ++l)
                {
                    std::vector<float> levels;
                    for (int rr = 1; rr <= kit::maxRoundRobins; ++rr)
                    {
                        auto f = kitDir.getChildFile (juce::String (piece.id) + "_v" + juce::String (l) + "_rr" + juce::String (rr) + ".flac");
                        std::unique_ptr<juce::AudioFormatReader> r (f.existsAsFile() ? flac.createReaderFor (f.createInputStream().release(), true) : nullptr);
                        if (r == nullptr)
                            break;
                        juce::AudioBuffer<float> b (2, (int) (0.03 * r->sampleRate));
                        r->read (&b, 0, b.getNumSamples(), 0, true, true);
                        levels.push_back (juce::Decibels::gainToDecibels (b.getRMSLevel (0, 0, b.getNumSamples())));
                    }
                    if (levels.empty())
                        break;
                    const auto [lo, hi] = std::minmax_element (levels.begin(), levels.end());
                    const juce::String where = juce::String (piece.id) + " capa " + juce::String (l);
                    expectLessThan (*hi - *lo, 1.0f, where + ": variantes con volumen distinto");
                    expectGreaterThan (*lo, previous + 1.0f, where + ": no suena más fuerte que la anterior");
                    previous = *hi;
                }
            }
        }

        beginTest (juce::String::fromUTF8 ("La apertura del charles alarga su cola"));
        {
            // Energía entre 60 y 250 ms tras un golpe de charles cerrado
            auto tail = [&] (float openness)
            {
                juce::AudioBuffer<float> b (2, 12000);
                b.clear();
                sampler->allNotesOff();
                sampler->render (b, 0, 2048);
                b.clear();
                sampler->setHatOpenness (openness);
                sampler->noteOn (42, 0.7f);
                sampler->render (b, 0, b.getNumSamples());
                return b.getRMSLevel (0, (int) (0.06 * 44100), (int) (0.19 * 44100));
            };
            const float closed = tail (0.0f), half = tail (0.3f), open = tail (0.6f);
            expectGreaterThan (half, closed * 1.5f);
            expectGreaterThan (open, half * 1.2f);
            sampler->setHatOpenness (0.0f);

            // Un golpe cerrado corta el abierto
            juce::AudioBuffer<float> b (2, 22050);
            b.clear();
            sampler->allNotesOff();
            sampler->render (b, 0, 2048);
            b.clear();
            sampler->noteOn (46, 0.8f);
            sampler->render (b, 0, 4410);
            sampler->noteOn (44, 0.01f); // pedal casi sin volumen
            sampler->render (b, 4410, b.getNumSamples() - 4410);
            expectLessThan (b.getRMSLevel (0, 11025, 11025), b.getRMSLevel (0, 0, 4410) * 0.05f);
        }

        beginTest ("Dos golpes iguales seguidos no repiten sample");
        auto hit = [&]
        {
            juce::AudioBuffer<float> b (2, 4096);
            b.clear();
            sampler->allNotesOff();
            sampler->render (b, 0, 1024); // deja apagarse la voz anterior
            b.clear();
            sampler->noteOn (38, 0.8f);
            sampler->render (b, 0, 4096);
            return b;
        };
        auto previous = hit();
        for (int i = 0; i < 12; ++i)
        {
            auto next = hit();
            float diff = 0.0f;
            for (int n = 0; n < 4096; ++n)
                diff += std::abs (next.getSample (0, n) - previous.getSample (0, n));
            expectGreaterThan (diff, 0.01f, "golpe " + juce::String (i + 2));
            previous = next;
        }

        beginTest ("El nivel de una pieza en la mezcla escala sus golpes");
        {
            const auto energy = [&] (float level)
            {
                sampler->setPieceLevel (kit::Snare, level);
                const auto b = hit();
                return b.getRMSLevel (0, 0, b.getNumSamples());
            };
            const float full = energy (1.0f), half = energy (0.5f);
            sampler->setPieceLevel (kit::Snare, 1.0f);
            expectWithinAbsoluteError (half / full, 0.5f, 0.08f); // con otro round robin, algo de margen
        }
    }
};

static SamplerTests samplerTests;
