#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include "core/Kit.h"
#include <array>

// Sampler de batería one-shot: cada nota dispara una pieza entera (ignora
// note-off), con capas de velocity, round robin, choke de hi-hat, apertura del
// charles (CC4) y polifonía.
class DrumSampler
{
public:
    // Busca cada sample por nombre ("kick_v1_rr1.flac") y lo carga. Cada pieza tiene las capas
    // y round robins que encuentre (v1, v2... hasta que falte uno). Devuelve las piezas sin samples.
    using SampleSource = std::function<std::unique_ptr<juce::InputStream> (const juce::String& fileName)>;

    juce::StringArray loadKit (const SampleSource& source)
    {
        juce::FlacAudioFormat flac;
        juce::StringArray missing;

        for (int p = 0; p < kit::NumPieces; ++p)
        {
            layerCount[(size_t) p] = 0;
            for (int l = 0; l < kit::maxLayers; ++l)
            {
                int found = 0;
                for (int rr = 0; rr < kit::maxRoundRobins; ++rr)
                {
                    auto& s = samples[(size_t) p][(size_t) l][(size_t) rr];
                    s.data.clear();
                    auto name = juce::String (kit::pieces[(size_t) p].id) + "_v" + juce::String (l + 1)
                                + "_rr" + juce::String (rr + 1) + ".flac";
                    auto stream = source (name);
                    std::unique_ptr<juce::AudioFormatReader> reader (
                        stream != nullptr ? flac.createReaderFor (stream.release(), true) : nullptr);
                    if (reader == nullptr)
                        break;
                    // En memoria a 16 bits estéreo intercalado (su resolución original): la mitad que en float
                    juce::AudioBuffer<float> tmp (2, (int) reader->lengthInSamples);
                    reader->read (&tmp, 0, tmp.getNumSamples(), 0, true, true);
                    s.data.resize ((size_t) tmp.getNumSamples() * 2);
                    for (int i = 0; i < tmp.getNumSamples(); ++i)
                        for (int ch = 0; ch < 2; ++ch)
                            s.data[(size_t) (2 * i + ch)] = (int16_t) juce::jlimit (-32767, 32767, juce::roundToInt (tmp.getSample (ch, i) * 32767.0f));
                    s.rate = reader->sampleRate;
                    ++found;
                }
                rrCount[(size_t) p][(size_t) l] = found;
                if (found == 0)
                    break;
                layerCount[(size_t) p] = l + 1;
            }
            if (layerCount[(size_t) p] == 0)
                missing.add (kit::pieces[(size_t) p].id);
        }
        return missing;
    }

    void prepare (double sampleRate)
    {
        hostSampleRate = sampleRate;
        for (auto& v : voices)
            v.active = false;
    }

    // Nivel de la pieza en la mezcla, encima de su equilibrio de fábrica (1 = sin cambio). Vale para
    // los golpes siguientes; los que ya suenan siguen igual
    void setPieceLevel (int piece, float gain) { pieceLevel[(size_t) piece] = gain; }

    // Apertura del charles para los próximos golpes cerrados (0 cerrado .. 1 casi abierto). Llega por
    // CC4, el pedal del charles en las baterías electrónicas.
    void setHatOpenness (float o) { hatOpenness = juce::jlimit (0.0f, 1.0f, o); }

    // velocity en rango 0..1
    void noteOn (int note, float velocity)
    {
        const int piece = kit::pieceForNote (note);
        if (piece < 0 || velocity <= 0.0f)
            return;
        velocity = juce::jlimit (0.0f, 1.0f, velocity);

        // Choke: cada golpe de charles corta lo que sonaba del anterior, como los platos al juntarse
        if (kit::isHat (piece))
            for (auto& v : voices)
                if (v.active && kit::isHat (v.piece))
                    startFade (v, 0.008);

        if (piece != kit::HatClosed)
        {
            startVoice (piece, velocity, 1.0f, 0.0, 0.0f);
            return;
        }
        // Charles cerrado según la apertura: la cola cae de 300 dB/s (cerrado) a 40 dB/s, y desde
        // un cuarto de apertura se mezcla algo del abierto (el chasquido de los platos sueltos)
        const float openMix = juce::jmax (0.0f, hatOpenness - 0.25f) * 0.8f;
        startVoice (piece, velocity, 1.0f - 0.5f * openMix, 0.012, 300.0f - 260.0f * hatOpenness);
        if (openMix > 0.0f)
            startVoice (kit::HatOpen, velocity, openMix, 0.0, 0.0f);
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

            const int16_t* x = v.sample->data.data();
            const int len = v.sample->numFrames();
            constexpr float scale = 1.0f / 32767.0f;

            for (int s = 0; s < num; ++s)
            {
                const int i0 = (int) v.pos;
                if (i0 + 1 >= len || v.fade <= 0.0f)
                {
                    v.active = false;
                    break;
                }

                const float frac = (float) (v.pos - (double) i0);
                const float g = v.gain * v.fade * v.env * scale;
                for (int ch = 0; ch < outCh; ++ch)
                {
                    const int c = juce::jmin (ch, 1);
                    const float a = x[2 * i0 + c], b = x[2 * (i0 + 1) + c];
                    out.addSample (ch, start + s, (a + frac * (b - a)) * g);
                }

                v.pos += v.step;
                v.fade -= v.fadeStep;
                if (v.hold > 0)
                    --v.hold;
                else
                    v.env *= v.decay;
                if (v.env < 1.0e-4f)
                    v.fade = 0.0f;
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
        std::vector<int16_t> data; // estéreo intercalado
        double rate = 44100.0;
        int numFrames() const { return (int) data.size() / 2; }
    };

    struct Voice
    {
        bool active = false;
        int piece = 0;
        const Sample* sample = nullptr;
        double pos = 0.0, step = 1.0;
        float gain = 1.0f, fade = 1.0f, fadeStep = 0.0f;
        int hold = 0;                     // muestras antes de que empiece a caer la cola
        float env = 1.0f, decay = 1.0f;   // cola: env se multiplica por decay en cada muestra
        uint64_t age = 0;
    };

    // Un golpe de la pieza. gainScale escala su volumen; con dbPerSecond > 0 la cola cae a ese ritmo
    // a partir de holdSeconds
    void startVoice (int piece, float velocity, float gainScale, double holdSeconds, float dbPerSecond)
    {
        const int layers = layerCount[(size_t) piece];
        if (layers == 0)
            return;
        const int layer = juce::jmin (layers - 1, (int) (velocity * (float) layers));

        // Round robin al azar, sin repetir el último golpe de esa capa (evita el efecto metralleta)
        const int numRR = rrCount[(size_t) piece][(size_t) layer];
        auto& last = lastRoundRobin[(size_t) piece][(size_t) layer];
        int rr = numRR > 1 ? rng.nextInt (numRR - 1) : 0;
        if (numRR > 1 && rr >= last)
            ++rr;
        last = rr;
        const auto& s = samples[(size_t) piece][(size_t) layer][(size_t) rr];
        if (s.numFrames() < 2)
            return;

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
        // Con muchas capas, cada una cubre poco margen de volumen
        const float layerPos = velocity * (float) layers - (float) layer;    // 0..1 dentro de la capa
        const float span = juce::jmin (0.45f, 1.8f / (float) layers);
        const float gain = (1.0f - span + span * layerPos) * pieceGain[(size_t) piece] * pieceLevel[(size_t) piece] * gainScale;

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
        v.env      = 1.0f;
        v.hold     = (int) (holdSeconds * hostSampleRate);
        v.decay    = dbPerSecond > 0.0f ? juce::Decibels::decibelsToGain (-dbPerSecond / (float) hostSampleRate) : 1.0f;
    }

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

    std::array<std::array<std::array<Sample, kit::maxRoundRobins>, kit::maxLayers>, kit::NumPieces> samples;
    std::array<int, kit::NumPieces> layerCount {};
    std::array<std::array<int, kit::maxLayers>, kit::NumPieces> rrCount {}, lastRoundRobin {};
    juce::Random rng { 1234 };
    // El charles va bajo en la mezcla: marca el tiempo sin tapar caja y bombo
    std::array<float, kit::NumPieces> pieceGain { 1.0f, 1.0f, 0.7f, 0.21f, 0.2f, 0.23f, 0.8f, 0.8f, 0.85f, 0.5f, 0.45f, 0.45f };
    std::array<float, kit::NumPieces> pieceLevel = [] { std::array<float, kit::NumPieces> a; a.fill (1.0f); return a; }();
    float hatOpenness = 0.0f;
    std::array<Voice, 64> voices;
    double hostSampleRate = 44100.0;
    uint64_t ageCounter = 0;
};
