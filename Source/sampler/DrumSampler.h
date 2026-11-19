#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include "core/Kit.h"
#include <array>

// Sampler de batería one-shot: cada nota dispara una pieza entera (ignora
// note-off), con capas de velocity, round robin, choke de hi-hat y polifonía.
class DrumSampler
{
public:
    // Busca cada sample por nombre ("kick_v1_rr1.flac") y lo carga.
    // Devuelve los que faltan.
    using SampleSource = std::function<std::unique_ptr<juce::InputStream> (const juce::String& fileName)>;

    juce::StringArray loadKit (const SampleSource& source)
    {
        juce::FlacAudioFormat flac;
        juce::StringArray missing;

        for (int p = 0; p < kit::NumPieces; ++p)
            for (int l = 0; l < kit::numLayers; ++l)
                for (int rr = 0; rr < kit::numRoundRobins; ++rr)
                {
                    auto name = juce::String (kit::pieces[(size_t) p].id) + "_v" + juce::String (l + 1)
                                + "_rr" + juce::String (rr + 1) + ".flac";
                    auto& s = samples[(size_t) p][(size_t) l][(size_t) rr];
                    s.buffer.setSize (0, 0);

                    auto stream = source (name);
                    std::unique_ptr<juce::AudioFormatReader> reader (
                        stream != nullptr ? flac.createReaderFor (stream.release(), true) : nullptr);
                    if (reader == nullptr)
                    {
                        missing.add (name);
                        continue;
                    }

                    s.buffer.setSize (2, (int) reader->lengthInSamples);
                    reader->read (&s.buffer, 0, s.buffer.getNumSamples(), 0, true, true);
                    s.rate = reader->sampleRate;
                }
        return missing;
    }

    void prepare (double sampleRate)
    {
        hostSampleRate = sampleRate;
        for (auto& v : voices)
            v.active = false;
    }

    // Volumen de cada pieza en la mezcla (0..2)
    void setPieceGain (int piece, float gain) { pieceGain[(size_t) piece] = gain; }

    // velocity en rango 0..1
    void noteOn (int note, float velocity)
    {
        const int piece = kit::pieceForNote (note);
        if (piece < 0 || velocity <= 0.0f)
            return;

        velocity = juce::jlimit (0.0f, 1.0f, velocity);
        const int layer = juce::jmin (kit::numLayers - 1, (int) (velocity * kit::numLayers));
        auto& rrCounter = nextRoundRobin[(size_t) piece];
        const auto& s = samples[(size_t) piece][(size_t) layer][(size_t) rrCounter];
        rrCounter = (rrCounter + 1) % kit::numRoundRobins;
        if (s.buffer.getNumSamples() < 2)
            return;

        // Choke: el hi-hat cerrado o pisado corta el abierto
        if (piece == kit::HatClosed || piece == kit::HatPedal)
            for (auto& v : voices)
                if (v.active && v.piece == kit::HatOpen)
                    startFade (v, 0.008);

        // Como mucho 4 golpes de la misma pieza sonando: el más antiguo se apaga rápido
        Voice* oldestSame = nullptr;
        int same = 0;
        for (auto& v : voices)
            if (v.active && v.piece == piece && v.fadeStep == 0.0f)
            {
                ++same;
                if (oldestSame == nullptr || v.age < oldestSame->age)
                    oldestSame = &v;
            }
        if (same >= 4 && oldestSame != nullptr)
            startFade (*oldestSame, 0.015);

        // Dentro de la capa, la velocity ajusta el volumen de forma continua
        const float layerPos = velocity * kit::numLayers - (float) layer;    // 0..1 dentro de la capa
        const float gain = (0.55f + 0.45f * layerPos) * pieceGain[(size_t) piece];

        auto& v = findVoice();
        v.active   = true;
        v.piece    = piece;
        v.sample   = &s;
        v.pos      = 0.0;
        v.step     = s.rate / hostSampleRate;
        v.gain     = gain;
        v.fade     = 1.0f;
        v.fadeStep = 0.0f;
        v.age      = ++ageCounter;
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

            const auto& buf = v.sample->buffer;
            const int len = buf.getNumSamples();
            const float* src[2] = { buf.getReadPointer (0), buf.getReadPointer (1) };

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
                    const float* x = src[juce::jmin (ch, 1)];
                    out.addSample (ch, start + s, (x[i0] + frac * (x[i0 + 1] - x[i0])) * g);
                }

                v.pos += v.step;
                v.fade -= v.fadeStep;
            }
        }
    }

    void allNotesOff()
    {
        for (auto& v : voices)
            if (v.active)
                startFade (v, 0.02);
    }

private:
    struct Sample
    {
        juce::AudioBuffer<float> buffer;
        double rate = 44100.0;
    };

    struct Voice
    {
        bool active = false;
        int piece = 0;
        const Sample* sample = nullptr;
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

    std::array<std::array<std::array<Sample, kit::numRoundRobins>, kit::numLayers>, kit::NumPieces> samples;
    std::array<int, kit::NumPieces> nextRoundRobin {};
    std::array<float, kit::NumPieces> pieceGain { 1.0f, 0.9f, 0.7f, 0.55f, 0.5f, 0.55f, 0.8f, 0.8f, 0.85f, 0.6f, 0.55f, 0.55f };
    std::array<Voice, 64> voices;
    double hostSampleRate = 44100.0;
    uint64_t ageCounter = 0;
};
