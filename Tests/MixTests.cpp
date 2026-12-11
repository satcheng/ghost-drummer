#include "mix/DrumBus.h"

class MixTests : public juce::UnitTest
{
public:
    MixTests() : juce::UnitTest ("Mezcla", "GhostDrummer") {}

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

    // Ruido por el bus, sin sala; devuelve su energía y la de sus diferencias (cuánto agudo lleva)
    static std::pair<double, double> body (float compression, float brightnessDb)
    {
        DrumBus bus;
        const int block = 512;
        bus.prepare (44100.0, block);
        juce::AudioBuffer<float> b (2, block);
        juce::Random rng (5);
        double all = 0.0, diff = 0.0;
        float last = 0.0f;
        for (int blk = 0; blk < 40; ++blk)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < block; ++i)
                    b.setSample (ch, i, 0.05f * (rng.nextFloat() * 2.0f - 1.0f));
            bus.process (b, 0.0f, compression, brightnessDb);
            for (int i = 0; blk >= 10 && i < block; ++i) // tras estabilizarse la compresión
            {
                const float x = b.getSample (0, i);
                all += x * x;
                diff += (x - last) * (x - last);
                last = x;
            }
        }
        return { all, diff };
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

        beginTest (juce::String::fromUTF8 ("La compresión en paralelo da más cuerpo; el brillo cambia los agudos"));
        {
            const auto natural = body (0.0f, 0.0f), punchy = body (1.0f, 0.0f), standard = body (0.5f, 0.0f);
            expectGreaterThan (punchy.first, standard.first);
            expectGreaterThan (standard.first, natural.first);
            const auto dark = body (0.5f, -6.0f), bright = body (0.5f, 6.0f);
            const auto treble = [] (std::pair<double, double> e) { return e.second / e.first; };
            expectGreaterThan (treble (bright), 1.1 * treble (standard));
            expectLessThan (treble (dark), treble (standard) / 1.1);
        }

        beginTest (juce::String::fromUTF8 ("En silencio el bus descansa y vuelve sin restos de lo que sonó"));
        {
            const double sr = 44100.0;
            const int block = 64;
            DrumBus used, fresh;
            used.prepare (sr, block);
            fresh.prepare (sr, block);
            juce::AudioBuffer<float> b (2, block), f (2, block);
            waitForRoom (used, b);
            waitForRoom (fresh, f);

            auto feed = [&] (DrumBus& bus, juce::AudioBuffer<float>& buf, bool withHit, float room)
            {
                buf.clear();
                if (withHit)
                    for (int i = 0; i < block; ++i)
                        for (int ch = 0; ch < 2; ++ch)
                            buf.setSample (ch, i, 0.5f * std::sin (0.3f * (float) i));
                bus.process (buf, room);
            };
            feed (used, b, true, 1.0f);
            bool silent = true;
            for (int k = 0; k < (int) (2.0 * sr) / block; ++k)
            {
                feed (used, b, false, 1.0f);
                if (k * block > 1.5 * sr) // pasada la cola: silencio exacto
                    silent = silent && b.getMagnitude (0, block) == 0.0f;
            }
            expect (silent, "tras la cola, silencio exacto");

            // El mismo golpe suena igual que en un bus que no ha tocado nada (tras el fundido con el que
            // JUCE cambia a la respuesta de la sala recién cargada)
            for (int k = 0; k < (int) (0.5 * sr) / block; ++k)
                feed (fresh, f, false, 1.0f);
            float diff = 0.0f;
            for (int k = 0; k < (int) (0.5 * sr) / block; ++k)
            {
                feed (used, b, k == 0, 1.0f);
                feed (fresh, f, k == 0, 1.0f);
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < block; ++i)
                        diff = juce::jmax (diff, std::abs (b.getSample (ch, i) - f.getSample (ch, i)));
            }
            expectLessThan (diff, 1.0e-5f, "sin restos al volver");
        }

        beginTest ("Con la sala a 0 no se calcula, y al subirla no vuelve la cola de antes");
        {
            const double sr = 44100.0;
            const int block = 256;
            DrumBus bus;
            bus.prepare (sr, block);
            juce::AudioBuffer<float> b (2, block);
            waitForRoom (bus, b);
            b.clear();
            for (int i = 0; i < 220; ++i)
                for (int ch = 0; ch < 2; ++ch)
                    b.setSample (ch, i, 0.8f * std::sin (0.2f * (float) i));
            bus.process (b, 0.0f);
            for (int k = 0; k < 4; ++k)
            {
                b.clear();
                bus.process (b, 0.0f);
            }
            float after = 0.0f;
            for (int k = 0; k < 20; ++k)
            {
                b.clear();
                bus.process (b, 1.0f);
                after = juce::jmax (after, b.getMagnitude (0, block));
            }
            expectLessThan (after, 1.0e-3f);
        }
    }

    static void waitForRoom (DrumBus& bus, juce::AudioBuffer<float>& b)
    {
        for (int i = 0; i < 200 && ! bus.roomReady(); ++i) // la respuesta de la sala carga en segundo plano
        {
            b.clear();
            bus.process (b, 1.0f);
            juce::Thread::sleep (5);
        }
    }
};

static MixTests mixTests;
