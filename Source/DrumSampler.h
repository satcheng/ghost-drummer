#pragma once
#include <JuceHeader.h>
#include <array>

// Sampler de batería one-shot: cada nota MIDI dispara una pieza entera
// (ignora note-off), con polifonía, velocity y choke de hi-hat.
class DrumSampler
{
public:
    struct Piece
    {
        juce::String name;
        juce::String fileName;
        int midiNote = 0;
        int chokedBy = -1;   // grupo que corta esta pieza (-1 = ninguno)
        int chokes   = -1;   // grupo que esta pieza corta al sonar (-1 = ninguno)
        juce::AudioBuffer<float> buffer;
        double fileSampleRate = 44100.0;
    };

    DrumSampler()
    {
        // Mapa General MIDI: 36 bombo, 38 caja, 42 HH cerrado, 44 HH pedal, 46 HH abierto
        pieces = {
            { "Bombo",          "kick.wav",         36, -1, -1 },
            { "Caja",           "snare.wav",        38, -1, -1 },
            { "Hi-hat cerrado", "hihat_closed.wav", 42, -1,  1 },
            { "Hi-hat pedal",   "hihat_pedal.wav",  44, -1,  1 },  // opcional
            { "Hi-hat abierto", "hihat_open.wav",   46,  1, -1 },
        };
    }

    // Carga los WAV de la carpeta. Devuelve los ficheros que no encontró.
    juce::StringArray loadSamples (const juce::File& folder)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        juce::StringArray missing;

        for (auto& p : pieces)
        {
            auto file = folder.getChildFile (p.fileName);
            std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));

            if (reader == nullptr)
            {
                missing.add (p.fileName);
                p.buffer.setSize (0, 0);
                continue;
            }

            const int len = (int) reader->lengthInSamples;
            p.buffer.setSize ((int) reader->numChannels, len);
            reader->read (&p.buffer, 0, len, 0, true, true);
            p.fileSampleRate = reader->sampleRate;
        }
        return missing;
    }

    void prepare (double sampleRate)
    {
        hostSampleRate = sampleRate;
        for (auto& v : voices)
            v.active = false;
    }

    // velocity en rango 0..1
    void noteOn (int note, float velocity)
    {
        for (int i = 0; i < (int) pieces.size(); ++i)
        {
            auto& p = pieces[(size_t) i];
            if (p.midiNote != note || p.buffer.getNumSamples() < 2)
                continue;

            // Choke: el HH cerrado/pedal corta al HH abierto
            if (p.chokes >= 0)
                for (auto& v : voices)
                    if (v.active && pieces[(size_t) v.piece].chokedBy == p.chokes)
                        startFade (v, 0.005); // 5 ms

            auto& v = findVoice();
            v.active   = true;
            v.piece    = i;
            v.pos      = 0.0;
            v.step     = p.fileSampleRate / hostSampleRate; // corrige si el WAV va a otra frecuencia
            v.gain     = std::pow (juce::jlimit (0.0f, 1.0f, velocity), 1.5f); // curva de velocity
            v.fade     = 1.0f;
            v.fadeStep = 0.0f;
            v.age      = ++ageCounter;
        }
    }

    // Suma las voces activas en out[start, start + num)
    void render (juce::AudioBuffer<float>& out, int start, int num)
    {
        if (num <= 0)
            return;

        const int outCh = out.getNumChannels();

        for (auto& v : voices)
        {
            if (! v.active)
                continue;

            auto& buf = pieces[(size_t) v.piece].buffer;
            const int len   = buf.getNumSamples();
            const int srcCh = buf.getNumChannels();

            for (int s = 0; s < num; ++s)
            {
                const int i0 = (int) v.pos;
                if (i0 + 1 >= len || v.fade <= 0.0f)
                {
                    v.active = false;
                    break;
                }

                const float frac = (float) (v.pos - (double) i0);
                const float g = v.gain * v.fade;

                for (int ch = 0; ch < outCh; ++ch)
                {
                    const float* src = buf.getReadPointer (juce::jmin (ch, srcCh - 1));
                    const float x = src[i0] + frac * (src[i0 + 1] - src[i0]); // interpolación lineal
                    out.addSample (ch, start + s, x * g);
                }

                v.pos += v.step;
                v.fade -= v.fadeStep;
            }
        }
    }

private:
    struct Voice
    {
        bool active = false;
        int piece = 0;
        double pos = 0.0, step = 1.0;
        float gain = 1.0f, fade = 1.0f, fadeStep = 0.0f;
        uint64_t age = 0;
    };

    void startFade (Voice& v, double seconds)
    {
        v.fadeStep = (float) (1.0 / juce::jmax (1.0, seconds * hostSampleRate));
    }

    Voice& findVoice()
    {
        Voice* oldest = &voices[0];
        for (auto& v : voices)
        {
            if (! v.active)
                return v;
            if (v.age < oldest->age)
                oldest = &v;
        }
        return *oldest; // robo de voz: la más antigua
    }

    std::vector<Piece> pieces;
    std::array<Voice, 32> voices;
    double hostSampleRate = 44100.0;
    uint64_t ageCounter = 0;
};
