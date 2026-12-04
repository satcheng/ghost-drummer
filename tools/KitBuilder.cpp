// Convierte los samples multimicro de DRSKit (DrumGizmo, CC-BY 4.0) en el kit que lleva el
// plugin: un FLAC estéreo por pieza, capa y golpe (hasta kit::maxLayers capas repartidas por la
// dinámica y hasta kit::maxRoundRobins golpes por capa), mezclado como en un disco: micro cercano,
// overheads y sala, ecualización, compresión y saturación suave.
//
// Uso: KitBuilder <carpeta descargada por fetch_kit.sh> <carpeta de salida>
#include <juce_audio_formats/juce_audio_formats.h>
#include "core/Kit.h"
#include <map>

namespace
{
struct Mic
{
    const char* dir;   // subcarpeta del micro
    float gain;
    bool usePan;       // los micros mono se colocan en el panorama
    float pan = -2.0f; // panorama fijo (micros de sala mono); -2 = el de la pieza
};

struct Source
{
    const char* dir;   // carpeta de la articulación
    std::vector<Mic> mics;
    float pan;         // -1 izquierda, 1 derecha (perspectiva del público)
};

// Todos los micros son mono. DRSKit nombra izquierda y derecha desde el batería y el plugin coloca
// el kit desde el público, así que los overheads y la sala van cruzados (L a la derecha).
// El micro de dentro del bombo y el de debajo de la caja están en polaridad opuesta a los de
// delante y arriba: van con ganancia negativa para que sumen en vez de restarse.
#define ROOM(oh, amb) { "OHL", oh, true, 0.8f }, { "OHR", oh, true, -0.8f }, { "AmbL", amb, true, 1.0f }, { "AmbR", amb, true, -1.0f }
const std::map<int, Source> sources {
    { kit::Kick,      { "Kdrum_without_contact", { { "Kdrum_front", 0.35f, true }, { "Kdrum_back", -1.0f, true }, ROOM (0.3f, 0.12f) }, 0.0f } },
    { kit::Snare,     { "Snare",             { { "Snare_top", 1.0f, true }, { "Snare_bottom", -0.35f, true }, ROOM (0.45f, 0.18f) }, 0.05f } },
    { kit::SideStick, { "Snare_rim",         { { "Snare_top", 1.0f, true }, ROOM (0.45f, 0.15f) }, 0.05f } },
    { kit::HatClosed, { "Hihat_closed",      { { "Hihat", 0.9f, true }, ROOM (0.45f, 0.15f) }, 0.35f } },
    { kit::HatPedal,  { "Hihat_foot",        { { "Hihat", 0.9f, true }, ROOM (0.45f, 0.15f) }, 0.35f } },
    { kit::HatOpen,   { "Hihat_open",        { { "Hihat", 0.9f, true }, ROOM (0.45f, 0.15f) }, 0.35f } },
    { kit::TomHigh,   { "Tom1",              { { "Tom1", 1.0f, true }, ROOM (0.45f, 0.15f) }, 0.2f } },
    { kit::TomMid,    { "Tom2",              { { "Tom2", 1.0f, true }, ROOM (0.45f, 0.15f) }, -0.1f } },
    { kit::TomFloor,  { "Tom3",              { { "Tom3", 1.0f, true }, ROOM (0.45f, 0.15f) }, -0.4f } },
    { kit::Crash,     { "Crash_right_shank", { ROOM (1.0f, 0.3f) }, 0.4f } },
    { kit::Ride,      { "Ride_tip",          { { "Ride", 0.8f, true }, ROOM (0.55f, 0.18f) }, -0.45f } },
    { kit::RideBell,  { "Ride_tip_bell",     { { "Ride", 0.8f, true }, ROOM (0.55f, 0.18f) }, -0.45f } },
};

juce::AudioBuffer<float> readFile (juce::AudioFormatManager& fm, const juce::File& f, double& rate)
{
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr)
        return {};
    juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
    r->read (&b, 0, b.getNumSamples(), 0, true, true);
    rate = r->sampleRate;
    return b;
}

// Velocity layers (números vl) que hay en la carpeta, de menor a mayor
std::vector<int> findLayers (const juce::File& dir)
{
    std::vector<int> layers;
    for (auto& f : dir.findChildFiles (juce::File::findFiles, false, "*_rr1.flac"))
    {
        auto name = f.getFileNameWithoutExtension();
        auto vl = name.fromLastOccurrenceOf ("_vl", false, false).upToFirstOccurrenceOf ("_", false, false);
        layers.push_back (vl.getIntValue());
    }
    std::sort (layers.begin(), layers.end());
    return layers;
}

juce::AudioBuffer<float> mixHit (juce::AudioFormatManager& fm, const juce::File& articulation,
                                 const Source& src, int layer, int rr, double& rate)
{
    juce::AudioBuffer<float> mix;
    const float angle = (src.pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f; // ley de potencia constante
    const float gl = std::cos (angle), gr = std::sin (angle);

    for (auto& mic : src.mics)
    {
        auto folder = articulation.getChildFile (mic.dir);
        auto files = folder.findChildFiles (juce::File::findFiles, false,
                                            "*_vl" + juce::String (layer) + "_rr" + juce::String (rr) + ".flac");
        if (files.isEmpty())
            continue;

        auto b = readFile (fm, files[0], rate);
        if (b.getNumSamples() == 0)
            continue;

        float ml = gl, mr = gr;
        if (mic.pan > -1.5f)
        {
            const float a = (mic.pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
            ml = std::cos (a);
            mr = std::sin (a);
        }

        if (mix.getNumSamples() < b.getNumSamples())
            mix.setSize (2, b.getNumSamples(), true, true);

        for (int ch = 0; ch < 2; ++ch)
        {
            const float panGain = (mic.usePan && b.getNumChannels() == 1) ? (ch == 0 ? ml : mr) : 1.0f;
            mix.addFrom (ch, 0, b, juce::jmin (ch, b.getNumChannels() - 1), 0, b.getNumSamples(), mic.gain * panGain);
        }
    }
    return mix;
}

// Ecualización por pieza, como la haría un técnico: el bombo de DRSKit retumba a ~47 Hz y tiene
// poco ataque, y la caja suena algo apagada
struct Band { enum Type { Peak, HighPass } type; double freq, q; float db; };
const std::map<int, std::vector<Band>> pieceEq {
    { kit::Kick,      { { Band::HighPass, 30, 0.7, 0 }, { Band::Peak, 47, 3.0, -7.0f }, { Band::Peak, 70, 1.0, 2.0f },
                        { Band::Peak, 350, 1.2, -4.0f }, { Band::Peak, 4000, 0.9, 7.0f } } },
    { kit::Snare,     { { Band::HighPass, 80, 0.7, 0 }, { Band::Peak, 200, 1.0, 1.5f }, { Band::Peak, 900, 1.5, -2.0f }, { Band::Peak, 5500, 0.8, 4.0f } } },
    { kit::SideStick, { { Band::HighPass, 120, 0.7, 0 } } },
    { kit::TomHigh,   { { Band::Peak, 400, 1.2, -3.0f }, { Band::Peak, 4000, 1.0, 3.0f } } },
    { kit::TomMid,    { { Band::Peak, 400, 1.2, -3.0f }, { Band::Peak, 4000, 1.0, 3.0f } } },
    { kit::TomFloor,  { { Band::Peak, 350, 1.2, -3.0f }, { Band::Peak, 4000, 1.0, 3.0f } } },
    { kit::HatClosed, { { Band::HighPass, 250, 0.7, 0 } } },
    { kit::HatPedal,  { { Band::HighPass, 250, 0.7, 0 } } },
    { kit::HatOpen,   { { Band::HighPass, 250, 0.7, 0 } } },
    { kit::Crash,     { { Band::HighPass, 200, 0.7, 0 } } },
    { kit::Ride,      { { Band::HighPass, 180, 0.7, 0 } } },
    { kit::RideBell,  { { Band::HighPass, 180, 0.7, 0 } } },
};
// Cola más corta: a partir de holdMs cae dbPerSecond (el bombo de DRSKit suena demasiado rato)
void shortenTail (juce::AudioBuffer<float>& b, double rate, double holdMs, float dbPerSecond)
{
    const int start = (int) (holdMs * 0.001 * rate);
    for (int i = start; i < b.getNumSamples(); ++i)
    {
        const float g = juce::Decibels::decibelsToGain (-dbPerSecond * (float) ((i - start) / rate));
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            b.setSample (ch, i, b.getSample (ch, i) * g);
    }
}

// Pegada, como en una mezcla: compresor con ataque lento (deja pasar el golpe y recoge el cuerpo)
// y saturación suave. El umbral va respecto al pico de cada golpe, así todas las capas tienen
// la misma forma; el nivel entre capas lo pone después el ajuste de capas.
struct Punch { float attackMs, releaseMs, thresholdDb, ratio, drive; };
const std::map<int, Punch> punchSettings {
    { kit::Kick,     { 10.0f,  90.0f, -16.0f, 4.0f, 1.6f } },
    { kit::Snare,    {  6.0f, 120.0f, -14.0f, 4.0f, 1.4f } },
    { kit::TomHigh,  { 10.0f, 150.0f, -14.0f, 3.0f, 1.2f } },
    { kit::TomMid,   { 10.0f, 150.0f, -14.0f, 3.0f, 1.2f } },
    { kit::TomFloor, { 10.0f, 150.0f, -14.0f, 3.0f, 1.2f } },
};

void punch (juce::AudioBuffer<float>& b, double rate, const Punch& p)
{
    const float peak = b.getMagnitude (0, b.getNumSamples());
    if (peak <= 0.0f)
        return;
    const float thr = peak * juce::Decibels::decibelsToGain (p.thresholdDb);
    const float att = std::exp (-1.0f / (p.attackMs * 0.001f * (float) rate));
    const float rel = std::exp (-1.0f / (p.releaseMs * 0.001f * (float) rate));
    float env = 0.0f;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        float in = 0.0f;
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            in = juce::jmax (in, std::abs (b.getSample (ch, i)));
        env = in > env ? att * env + (1.0f - att) * in : rel * env + (1.0f - rel) * in;
        float g = 1.0f;
        if (env > thr)
            g = std::pow (env / thr, 1.0f / p.ratio - 1.0f);
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
        {
            // saturación suave a nivel fijo (respecto al pico del golpe)
            const float x = b.getSample (ch, i) * g / peak;
            b.setSample (ch, i, std::tanh (p.drive * x) / std::tanh (p.drive) * peak);
        }
    }
}

void equalise (juce::AudioBuffer<float>& b, double rate, int piece)
{
    auto it = pieceEq.find (piece);
    if (it == pieceEq.end())
        return;
    for (auto& band : it->second)
    {
        const auto c = band.type == Band::HighPass
                         ? juce::IIRCoefficients::makeHighPass (rate, band.freq, band.q)
                         : juce::IIRCoefficients::makePeakFilter (rate, band.freq, band.q, juce::Decibels::decibelsToGain (band.db));
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
        {
            juce::IIRFilter f;
            f.setCoefficients (c);
            f.processSamples (b.getWritePointer (ch), b.getNumSamples());
        }
    }
}

// Recorta la cola cuando cae 60 dB por debajo del pico (o al máximo de la pieza) con fade final
void trim (juce::AudioBuffer<float>& b, double rate, float maxSeconds)
{
    const float peak = b.getMagnitude (0, b.getNumSamples());
    const float floorLevel = peak * 0.001f;
    int end = 0;
    for (int i = 0; i < b.getNumSamples(); ++i)
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            if (std::abs (b.getSample (ch, i)) > floorLevel)
                end = i;

    const int len = juce::jmin (end + 1, (int) (maxSeconds * rate));
    const int fade = juce::jmin (len, (int) (0.05 * rate));
    b.setSize (b.getNumChannels(), len, true);
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        b.applyGainRamp (ch, len - fade, fade, 1.0f, 0.0f);
}
} // namespace

int main (int argc, char* argv[])
{
    if (argc < 3)
    {
        std::cerr << "Uso: KitBuilder <carpeta drs> <carpeta salida>\n";
        return 1;
    }

    const juce::File srcRoot = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]).getChildFile ("Samples");
    const juce::File outDir  = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);
    outDir.createDirectory();

    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    juce::FlacAudioFormat flac;

    // Sin restos de un kit anterior con otras capas
    for (auto& f : outDir.findChildFiles (juce::File::findFiles, false, "*.flac"))
        f.deleteFile();

    for (auto& [piece, src] : sources)
    {
        const auto& info = kit::pieces[(size_t) piece];
        auto articulation = srcRoot.getChildFile (src.dir);
        auto found = findLayers (articulation.getChildFile (src.mics[0].dir));
        if (found.empty())
        {
            std::cerr << info.id << ": no hay capas en " << articulation.getFullPathName() << "\n";
            return 1;
        }
        // Hasta maxLayers capas repartidas entre la más floja y la más fuerte
        std::vector<int> layers;
        const int k = juce::jmin ((int) found.size(), kit::maxLayers);
        for (int i = 0; i < k; ++i)
            layers.push_back (found[(size_t) (k == 1 ? found.size() - 1 : (size_t) std::lround (i * (found.size() - 1) / (double) (k - 1)))]);

        // Round robins: los que haya en cada capa (hasta maxRoundRobins)
        std::vector<int> rrCount, first; // golpes por capa y dónde empieza cada capa en hits
        for (auto l : layers)
        {
            first.push_back (rrCount.empty() ? 0 : first.back() + rrCount.back());
            rrCount.push_back (juce::jmin (kit::maxRoundRobins,
                                           articulation.getChildFile (src.mics[0].dir)
                                               .findChildFiles (juce::File::findFiles, false, "*_vl" + juce::String (l) + "_rr*.flac").size()));
        }

        // Mezcla todas las capas y normaliza la pieza entera (respeta la diferencia entre capas)
        std::vector<juce::AudioBuffer<float>> hits;
        double rate = 44100.0;
        float piecePeak = 0.0f;
        for (size_t li = 0; li < layers.size(); ++li)
            for (int rr = 1, l = layers[li]; rr <= rrCount[li]; ++rr)
            {
                auto b = mixHit (fm, articulation, src, l, rr, rate);
                if (b.getNumSamples() == 0)
                {
                    std::cerr << info.id << ": falta la capa " << l << " rr" << rr << "\n";
                    return 1;
                }
                equalise (b, rate, piece);
                if (auto it = punchSettings.find (piece); it != punchSettings.end())
                    punch (b, rate, it->second);
                if (piece == kit::Kick) // después del compresor, como una puerta
                    shortenTail (b, rate, 60.0, 55.0f);
                trim (b, rate, info.maxSeconds);
                piecePeak = juce::jmax (piecePeak, b.getMagnitude (0, b.getNumSamples()));
                hits.push_back (std::move (b));
            }

        // Volumen coherente: las variantes de una capa suenan igual de fuertes (cambian de timbre, no
        // de nivel) y cada capa al menos 1,5 dB por encima de la anterior. Los samples originales
        // tienen saltos de hasta 5 dB que se oyen como golpes que se escapan.
        {
            auto attackDb = [rate] (const juce::AudioBuffer<float>& b)
            {
                const int n = juce::jmin (b.getNumSamples(), (int) (0.03 * rate));
                return juce::Decibels::gainToDecibels (b.getRMSLevel (0, 0, n), -120.0f);
            };
            float previous = -200.0f;
            piecePeak = 0.0f;
            for (int l = 0; l < (int) layers.size(); ++l)
            {
                float mean = 0.0f;
                const int numRR = rrCount[(size_t) l];
                for (int rr = 0; rr < numRR; ++rr)
                    mean += attackDb (hits[(size_t) (first[(size_t) l] + rr)]) / (float) numRR;
                const float target = juce::jmax (mean, previous + 1.5f);
                for (int rr = 0; rr < numRR; ++rr)
                {
                    auto& b = hits[(size_t) (first[(size_t) l] + rr)];
                    b.applyGain (juce::Decibels::decibelsToGain (target - attackDb (b)));
                    piecePeak = juce::jmax (piecePeak, b.getMagnitude (0, b.getNumSamples()));
                }
                previous = target;
            }
        }

        const float gain = 0.89f / piecePeak; // -1 dBFS en el golpe más fuerte
        int i = 0;
        for (int l = 0; l < (int) layers.size(); ++l)
            for (int rr = 1; rr <= rrCount[(size_t) l]; ++rr, ++i)
            {
                auto& b = hits[(size_t) i];
                b.applyGain (gain);
                auto out = outDir.getChildFile (juce::String (info.id) + "_v" + juce::String (l + 1)
                                                + "_rr" + juce::String (rr) + ".flac");
                out.deleteFile();
                std::unique_ptr<juce::OutputStream> stream (out.createOutputStream().release());
                auto w = flac.createWriterFor (stream, juce::AudioFormatWriterOptions{}
                                                           .withSampleRate (rate)
                                                           .withNumChannels (2)
                                                           .withBitsPerSample (16));
                if (w == nullptr)
                    return 1;
                w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            }

        std::cout << info.id << ": capas (golpes)";
        for (size_t li = 0; li < layers.size(); ++li)
            std::cout << " " << layers[li] << "(" << rrCount[li] << ")";
        std::cout << "\n";
    }
    return 0;
}
