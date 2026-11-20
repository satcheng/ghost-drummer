#include "sampler/DrumSampler.h"

class SamplerTests : public juce::UnitTest
{
public:
    SamplerTests() : juce::UnitTest ("Sampler", "deGuevara") {}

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
    }
};

static SamplerTests samplerTests;
