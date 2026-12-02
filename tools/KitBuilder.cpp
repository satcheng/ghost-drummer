// Convierte los samples multimicro de Big Rusty Drums (Karoryfer, CC0) en el
// kit que lleva el plugin: un FLAC estéreo por pieza, capa y round robin
// (hasta kit::maxLayers capas repartidas por la dinámica y kit::maxRoundRobins golpes por capa).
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
};

struct Source
{
    const char* dir;   // carpeta de la articulación
    std::vector<Mic> mics;
    float pan;         // -1 izquierda, 1 derecha (perspectiva del público)
};

// Mezcla: micro cercano más overheads, que dan la imagen estéreo
const std::map<int, Source> sources {
    { kit::Kick,      { "kick_24/kick",       { { "kick", 1.0f, true }, { "oh", 0.5f, false } },               0.0f } },
    { kit::Snare,     { "snare_14/center",    { { "top", 1.0f, true }, { "btm", 0.3f, true }, { "oh", 0.5f, false } }, 0.05f } },
    { kit::SideStick, { "snare_14/sidestick", { { "top", 1.0f, true }, { "oh", 0.5f, false } },                 0.05f } },
    { kit::HatClosed, { "hihat_14/cl",        { { "cl", 0.9f, true }, { "oh", 0.5f, false } },                  0.35f } },
    { kit::HatPedal,  { "hihat_14/chik",      { { "cl", 0.9f, true }, { "oh", 0.5f, false } },                  0.35f } },
    { kit::HatOpen,   { "hihat_14/open",      { { "cl", 0.9f, true }, { "oh", 0.5f, false } },                  0.35f } },
    { kit::TomHigh,   { "tom_14/center",      { { "cl", 1.0f, true }, { "oh", 0.5f, false } },                  0.2f } },
    { kit::TomMid,    { "tom_15/center",      { { "cl", 1.0f, true }, { "oh", 0.5f, false } },                 -0.1f } },
    { kit::TomFloor,  { "tom_18/center",      { { "cl", 1.0f, true }, { "oh", 0.5f, false } },                 -0.4f } },
    { kit::Crash,     { "crash_17/cr",        { { "cl", 0.8f, true }, { "oh", 0.7f, false } },                  0.4f } },
    { kit::Ride,      { "ride_22/rd",         { { "cl", 0.8f, true }, { "oh", 0.6f, false } },                 -0.45f } },
    { kit::RideBell,  { "ride_22/bl",         { { "cl", 0.8f, true }, { "oh", 0.6f, false } },                 -0.45f } },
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

        if (mix.getNumSamples() < b.getNumSamples())
            mix.setSize (2, b.getNumSamples(), true, true);

        for (int ch = 0; ch < 2; ++ch)
        {
            const float panGain = (mic.usePan && b.getNumChannels() == 1) ? (ch == 0 ? gl : gr) : 1.0f;
            mix.addFrom (ch, 0, b, juce::jmin (ch, b.getNumChannels() - 1), 0, b.getNumSamples(), mic.gain * panGain);
        }
    }
    return mix;
}

// Ecualización de mezcla por pieza, como la haría un técnico al grabar el kit
struct Band { enum Type { Peak, HighPass } type; double freq, q; float db; };
const std::map<int, std::vector<Band>> pieceEq {
    { kit::Kick,      { { Band::Peak, 60, 1.0, 2.0f }, { Band::Peak, 380, 1.4, -5.0f }, { Band::Peak, 4000, 1.0, 4.0f } } },   // menos cartón, más mazo
    { kit::Snare,     { { Band::HighPass, 70, 0.7, 0 }, { Band::Peak, 220, 1.0, 2.0f }, { Band::Peak, 900, 1.5, -2.5f }, { Band::Peak, 6000, 0.8, 3.0f } } },
    { kit::TomHigh,   { { Band::Peak, 400, 1.2, -3.0f }, { Band::Peak, 4000, 1.0, 2.0f } } },
    { kit::TomMid,    { { Band::Peak, 400, 1.2, -3.0f }, { Band::Peak, 4000, 1.0, 2.0f } } },
    { kit::TomFloor,  { { Band::Peak, 350, 1.2, -3.0f }, { Band::Peak, 4000, 1.0, 2.0f } } },
    { kit::HatClosed, { { Band::HighPass, 250, 0.7, 0 } } },
    { kit::HatPedal,  { { Band::HighPass, 250, 0.7, 0 } } },
    { kit::HatOpen,   { { Band::HighPass, 250, 0.7, 0 } } },
    { kit::Crash,     { { Band::HighPass, 200, 0.7, 0 } } },
    { kit::Ride,      { { Band::HighPass, 180, 0.7, 0 } } },
    { kit::RideBell,  { { Band::HighPass, 180, 0.7, 0 } } },
};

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
        std::cerr << "Uso: KitBuilder <carpeta brd> <carpeta salida>\n";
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

        // Round robins: los que haya en todas las capas elegidas (hasta maxRoundRobins)
        int numRR = kit::maxRoundRobins;
        for (auto l : layers)
            numRR = juce::jmin (numRR, articulation.getChildFile (src.mics[0].dir)
                                           .findChildFiles (juce::File::findFiles, false, "*_vl" + juce::String (l) + "_rr*.flac").size());

        // Mezcla todas las capas y normaliza la pieza entera (respeta la diferencia entre capas)
        std::vector<juce::AudioBuffer<float>> hits;
        double rate = 44100.0;
        float piecePeak = 0.0f;
        for (auto l : layers)
            for (int rr = 1; rr <= numRR; ++rr)
            {
                auto b = mixHit (fm, articulation, src, l, rr, rate);
                if (b.getNumSamples() == 0)
                {
                    std::cerr << info.id << ": falta la capa " << l << " rr" << rr << "\n";
                    return 1;
                }
                equalise (b, rate, piece);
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
                for (int rr = 0; rr < numRR; ++rr)
                    mean += attackDb (hits[(size_t) (l * numRR + rr)]) / (float) numRR;
                const float target = juce::jmax (mean, previous + 1.5f);
                for (int rr = 0; rr < numRR; ++rr)
                {
                    auto& b = hits[(size_t) (l * numRR + rr)];
                    b.applyGain (juce::Decibels::decibelsToGain (target - attackDb (b)));
                    piecePeak = juce::jmax (piecePeak, b.getMagnitude (0, b.getNumSamples()));
                }
                previous = target;
            }
        }

        const float gain = 0.89f / piecePeak; // -1 dBFS en el golpe más fuerte
        int i = 0;
        for (int l = 0; l < (int) layers.size(); ++l)
            for (int rr = 1; rr <= numRR; ++rr, ++i)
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

        std::cout << info.id << ": " << numRR << " rr, capas";
        for (auto v : layers)
            std::cout << " " << v;
        std::cout << "\n";
    }
    return 0;
}
