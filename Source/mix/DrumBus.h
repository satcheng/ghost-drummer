#pragma once
#include <juce_dsp/juce_dsp.h>

// Procesado del bus de batería, como en una mezcla de disco:
// 1. Sala: el kit seco convolucionado con la respuesta de una habitación (envío).
// 2. Compresión en paralelo: una copia muy comprimida mezclada por debajo da densidad sin quitar ataque.
// 3. Compresión de bus suave que pega el kit y la sala.
// 4. Saturación suave.
// Se ejecuta en el hilo de audio: los búferes se reservan en prepare.
class DrumBus
{
public:
    void prepare (double sampleRate, int maxBlock)
    {
        const juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) juce::jmax (1, maxBlock), 2 };
        glue.prepare (spec);
        glue.setThreshold (-18.0f);
        glue.setRatio (3.0f);
        glue.setAttack (10.0f);   // deja pasar el ataque: conserva la pegada
        glue.setRelease (120.0f);

        crush.prepare (spec);
        crush.setThreshold (-32.0f);
        crush.setRatio (8.0f);
        crush.setAttack (1.5f);
        crush.setRelease (70.0f);

        room.prepare (spec);
        room.loadImpulseResponse (makeRoomImpulse (sampleRate), sampleRate, juce::dsp::Convolution::Stereo::yes,
                                  juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::yes);
        room.reset();

        roomBuf.setSize (2, juce::jmax (1, maxBlock));
        crushBuf.setSize (2, juce::jmax (1, maxBlock));
    }

    // roomAmount 0..1 (knob Sala)
    void process (juce::AudioBuffer<float>& buffer, float roomAmount)
    {
        const int n = buffer.getNumSamples();
        if (buffer.getNumChannels() != 2 || n == 0)
            return;
        roomBuf.setSize (2, n, false, false, true);
        crushBuf.setSize (2, n, false, false, true);

        // La sala siempre procesa (su cola tiene que seguir sonando aunque se baje el knob)
        for (int ch = 0; ch < 2; ++ch)
        {
            roomBuf.copyFrom (ch, 0, buffer, ch, 0, n);
            crushBuf.copyFrom (ch, 0, buffer, ch, 0, n);
        }
        process (room, roomBuf);
        process (crush, crushBuf);

        for (int ch = 0; ch < 2; ++ch)
        {
            buffer.addFrom (ch, 0, crushBuf, ch, 0, n, parallelLevel);
            buffer.addFrom (ch, 0, roomBuf, ch, 0, n, roomGain * roomAmount);
        }
        process (glue, buffer);

        // +2 dB de compensación y saturación suave (tanh casi lineal por debajo de -12 dBFS)
        const float makeup = juce::Decibels::decibelsToGain (2.0f);
        for (int ch = 0; ch < 2; ++ch)
        {
            auto* x = buffer.getWritePointer (ch);
            for (int i = 0; i < n; ++i)
                x[i] = std::tanh (drive * makeup * x[i]) / drive;
        }
    }

    // Respuesta de una sala de unos 5 x 6 m: primeras reflexiones de paredes, suelo y techo, y
    // una cola difusa que cae 60 dB en rt60 segundos y pierde agudos según se apaga.
    static juce::AudioBuffer<float> makeRoomImpulse (double sampleRate, float rt60 = 0.7f)
    {
        const int len = (int) (sampleRate * rt60 * 1.1);
        juce::AudioBuffer<float> ir (2, len);
        ir.clear();
        juce::Random rng (7);

        static constexpr float reflections[] = { 0.0068f, 0.0094f, 0.0121f, 0.0153f, 0.0187f, 0.0226f, 0.0262f, 0.0311f, 0.0358f, 0.0417f };
        for (int i = 0; i < (int) std::size (reflections); ++i)
            for (int ch = 0; ch < 2; ++ch)
            {
                // cada oído recibe la reflexión algo antes o después: da anchura
                const float t = reflections[i] * (ch == 0 ? 1.0f : 1.0f + 0.08f * (float) ((i % 3) - 1));
                const int idx = juce::jmin (len - 1, (int) (t * sampleRate));
                ir.addSample (ch, idx, 0.6f * std::pow (0.8f, (float) i) * (rng.nextBool() ? 1.0f : -1.0f));
            }

        const double start = 0.012;
        for (int ch = 0; ch < 2; ++ch)
        {
            float y = 0.0f;
            for (int i = (int) (start * sampleRate); i < len; ++i)
            {
                const double t = i / sampleRate;
                const float env = (float) (std::exp (-6.91 * t / rt60) * juce::jmin (1.0, (t - start) / 0.02));
                const double fc = 1500.0 + 8000.0 * std::exp (-3.0 * t);
                const float a = (float) std::exp (-2.0 * juce::MathConstants<double>::pi * fc / sampleRate);
                y = (1.0f - a) * (rng.nextFloat() * 2.0f - 1.0f) + a * y;
                ir.addSample (ch, i, 0.5f * y * env);
            }
            // Sin graves acumulados en la sala: el bombo ya los tiene
            juce::IIRFilter hp;
            hp.setCoefficients (juce::IIRCoefficients::makeHighPass (sampleRate, 110.0));
            hp.processSamples (ir.getWritePointer (ch), len);
        }
        return ir;
    }

    // Tras prepare, JUCE usa un impulso de una muestra hasta que carga la sala en segundo plano
    bool roomReady() const { return room.getCurrentIRSize() > 1000; }

private:
    template <typename P>
    static void process (P& processor, juce::AudioBuffer<float>& b)
    {
        juce::dsp::AudioBlock<float> blk (b);
        processor.process (juce::dsp::ProcessContextReplacing<float> (blk));
    }

    static constexpr float parallelLevel = 0.35f;
    static constexpr float roomGain = 2.5f;  // con el knob al máximo, la cola queda ~11 dB por debajo del golpe
    static constexpr float drive = 1.3f;

    juce::dsp::Compressor<float> glue, crush;
    juce::dsp::Convolution room;
    juce::AudioBuffer<float> roomBuf, crushBuf;
};
