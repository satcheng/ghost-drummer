#pragma once
#include <juce_dsp/juce_dsp.h>

// Procesado del bus de batería, como en una mezcla de disco:
// 1. Sala: el kit seco convolucionado con la respuesta de una habitación (envío).
// 2. Compresión en paralelo: una copia muy comprimida mezclada por debajo da densidad sin quitar ataque.
// 3. Compresión de bus suave que pega el kit y la sala.
// 4. Brillo: un shelving de agudos suave (0 dB = sin cambio).
// 5. Saturación suave.
// Se ejecuta en el hilo de audio: los búferes se reservan en prepare.
// Para gastar poco: la sala va en convolución no uniforme (coste estable con buffers pequeños), no
// se calcula con el knob a 0 y, tras un rato sin golpes (más que la cola de la sala), el bus no
// procesa nada. El sonido no cambia.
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
        idleAfterSamples = (int) (sampleRate * idleSeconds);
        silentSamples = 0;
        idle = false;
        roomStale = false;
        crushBuf.setSize (2, juce::jmax (1, maxBlock));

        currentSampleRate = sampleRate;
        shelf.state = juce::dsp::IIR::Coefficients<float>::makeHighShelf (sampleRate, shelfHz, shelfQ, 1.0f);
        shelf.prepare (spec);
        shelfDb = 0.0f;
    }

    // roomAmount 0..1 (knob Sala); compression 0..1 (0,5 = la mezcla de fábrica); brightnessDb -6..6
    void process (juce::AudioBuffer<float>& buffer, float roomAmount, float compression = 0.5f, float brightnessDb = 0.0f)
    {
        const int n = buffer.getNumSamples();
        if (buffer.getNumChannels() != 2 || n == 0)
            return;

        // Sin golpes durante más que la cola de la sala y la compresión, la salida es silencio:
        // no se procesa. Al volver, todo arranca limpio (sin restos de lo que sonó antes)
        if (buffer.getMagnitude (0, n) < silenceLevel)
        {
            silentSamples = juce::jmin (silentSamples + n, idleAfterSamples + 1);
            if (silentSamples > idleAfterSamples)
            {
                if (! idle)
                {
                    room.reset();
                    crush.reset();
                    glue.reset();
                    shelf.reset();
                    idle = true;
                }
                buffer.clear();
                return;
            }
        }
        else
        {
            silentSamples = 0;
            idle = false;
        }

        roomBuf.setSize (2, n, false, false, true);
        crushBuf.setSize (2, n, false, false, true);
        for (int ch = 0; ch < 2; ++ch)
            crushBuf.copyFrom (ch, 0, buffer, ch, 0, n);
        process (crush, crushBuf);

        // Con el knob a 0 la sala no suena (su nivel va por el knob, también el de la cola): no se calcula.
        // Al volver a subirlo arranca sin la cola de antes
        const bool roomOn = roomAmount > 0.0f;
        if (roomOn)
        {
            if (roomStale)
            {
                room.reset();
                roomStale = false;
            }
            for (int ch = 0; ch < 2; ++ch)
                roomBuf.copyFrom (ch, 0, buffer, ch, 0, n);
            process (room, roomBuf);
        }
        else
            roomStale = true;

        for (int ch = 0; ch < 2; ++ch)
        {
            buffer.addFrom (ch, 0, crushBuf, ch, 0, n, maxParallelLevel * juce::jlimit (0.0f, 1.0f, compression));
            if (roomOn)
                buffer.addFrom (ch, 0, roomBuf, ch, 0, n, roomGain * roomAmount);
        }
        process (glue, buffer);

        // Coeficientes nuevos solo si cambia el brillo; se copian en los que ya hay: no reserva memoria
        brightnessDb = juce::jlimit (-6.0f, 6.0f, brightnessDb);
        if (std::abs (brightnessDb - shelfDb) > 0.01f)
        {
            *shelf.state = juce::dsp::IIR::ArrayCoefficients<float>::makeHighShelf (currentSampleRate, shelfHz, shelfQ,
                                                                                     juce::Decibels::decibelsToGain (brightnessDb));
            shelfDb = brightnessDb;
        }
        process (shelf, buffer);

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

    static constexpr float maxParallelLevel = 0.7f; // con compression 0,5 queda en 0,35, la mezcla de fábrica
    static constexpr float shelfHz = 4000.0f, shelfQ = 0.707f;
    static constexpr float roomGain = 2.5f;  // con el knob al máximo, la cola queda ~11 dB por debajo del golpe
    static constexpr float drive = 1.3f;
    static constexpr float silenceLevel = 1.0e-6f; // -120 dBFS
    static constexpr double idleSeconds = 1.2;     // cola de la sala (0,77 s) y release de la compresión, con margen

    juce::dsp::Compressor<float> glue, crush;
    juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>, juce::dsp::IIR::Coefficients<float>> shelf;
    double currentSampleRate = 44100.0;
    float shelfDb = 0.0f;
    // Cabeza en trozos del tamaño del bloque y cola en trozos de 1024: mismo resultado, menos coste con buffers pequeños
    juce::dsp::Convolution room { juce::dsp::Convolution::NonUniform { 1024 } };
    int idleAfterSamples = 0, silentSamples = 0;
    bool idle = false, roomStale = false;
    juce::AudioBuffer<float> roomBuf, crushBuf;
};
