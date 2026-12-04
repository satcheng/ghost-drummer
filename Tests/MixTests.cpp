#include "mix/DrumBus.h"

class MixTests : public juce::UnitTest
{
public:
    MixTests() : juce::UnitTest ("Mezcla", "deGuevara") {}

    // Un golpe seco (ruido de 5 ms) por el bus; devuelve la energía de la cola (de 60 a 400 ms) y del golpe
    std::pair<double, double> hit (float roomAmount, float level, float& peak)
    {
        DrumBus bus;
        const double sr = 44100.0;
        const int block = 512;
        bus.prepare (sr, block);
        juce::AudioBuffer<float> b (2, block);
        for (int i = 0; i < 200 && ! bus.roomReady(); ++i) // la respuesta de la sala carga en segundo plano
        {
            b.clear();
            bus.process (b, roomAmount);
            juce::Thread::sleep (5);
        }
        juce::Random rng (3);
        double tail = 0.0, head = 0.0;
        peak = 0.0f;
        for (int blk = 0; blk < (int) (0.5 * sr) / block; ++blk)
        {
            b.clear();
            if (blk == 0)
                for (int i = 0; i < 220; ++i)
                    for (int ch = 0; ch < 2; ++ch)
                        b.setSample (ch, i, level * (rng.nextFloat() * 2.0f - 1.0f));
            bus.process (b, roomAmount);
            peak = juce::jmax (peak, b.getMagnitude (0, block));
            for (int i = 0; i < block; ++i)
            {
                const double t = (blk * block + i) / sr;
                const double e = b.getSample (0, i) * b.getSample (0, i);
                if (t < 0.02)
                    head += e;
                else if (t > 0.06 && t < 0.4)
                    tail += e;
            }
        }
        return { tail, head };
    }

    void runTest() override
    {
        float peak = 0.0f;
        beginTest ("La sala deja cola; sin sala, no");
        auto [dryTail, dryHead] = hit (0.0f, 0.5f, peak);
        auto [wetTail, wetHead] = hit (1.0f, 0.5f, peak);
        logMessage ("cola/golpe con la sala al máximo: " + juce::String (juce::Decibels::gainToDecibels (std::sqrt (wetTail / wetHead)), 1) + " dB");
        expectLessThan (dryTail, 1.0e-6 * dryHead);
        expectGreaterThan (wetTail, 0.01 * wetHead);
        expectLessThan (wetTail, wetHead);

        beginTest ("La saturación no pasa de 0 dBFS");
        hit (1.0f, 4.0f, peak);
        expectLessOrEqual (peak, 1.0f);
    }
};

static MixTests mixTests;
