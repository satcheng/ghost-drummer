// Convierte el Groove MIDI Dataset (Magenta, CC BY 4.0) en la biblioteca de
// grooves del plugin (Resources/grooves.bin). Solo 4/4 y los estilos del plugin.
//
// Uso: GrooveBuilder <carpeta groove del dataset> <fichero de salida>
#include <juce_audio_basics/juce_audio_basics.h>
#include "core/Kit.h"
#include "groove/GrooveLibrary.h"

namespace
{
// Estilo del plugin para cada estilo del dataset (-1: no se usa)
int mapStyle (const juce::String& s)
{
    using S = groove::Style;
    const auto main = s.upToFirstOccurrenceOf ("/", false, false);
    if (s == "rock/shuffle" || main == "blues" || s == "jazz" || s == "jazz/swing" || s == "jazz/mediumfast")
        return S::Shuffle;
    if (main == "rock" || main == "punk")                                  return S::Rock;
    if (main == "pop" || main == "soul" || main == "dance" || main == "country" || main == "gospel")
        return S::Pop;
    if (main == "funk" || main == "neworleans" || s == "jazz/funk" || s == "jazz/fusion" || s == "jazz/linear")
        return S::Funk;
    if (main == "hiphop")                                                  return S::HipHop;
    if (main == "latin" || main == "afrocuban" || main == "afrobeat" || main == "highlife")
        return S::Latin;
    return -1;
}

// El batería del dataset se mueve respecto al clic a lo largo de la toma (hasta 30-40 ms).
// Sobre una toma grabada a clic eso suena descuadrado: se quita la deriva de cada compás
// (mediana de los golpes en negras) y se limita el microtiming que queda a ±25 ms,
// medido contra la semicorchea o el tresillo más cercano (respeta el swing).
void tighten (std::vector<std::vector<groove::Hit>>& bars, int bpm)
{
    constexpr int q = groove::ticksPerBeat;
    const int maxDev = juce::jmax (8, (int) std::lround (0.025 * bpm / 60.0 * q));
    for (auto& bar : bars)
    {
        std::vector<int> devs;
        for (auto& h : bar)
        {
            const int dev = h.offset - (int) std::lround (h.offset / (double) q) * q;
            if (std::abs (dev) < q / 8 && h.velocity > 40)
                devs.push_back (dev);
        }
        int drift = 0;
        if (devs.size() >= 2)
        {
            std::nth_element (devs.begin(), devs.begin() + (long) devs.size() / 2, devs.end());
            drift = devs[devs.size() / 2];
        }
        for (auto& h : bar)
        {
            const int off = h.offset - drift;
            const int g16 = (int) std::lround (off / (q / 4.0)) * (q / 4);
            const int g3 = (int) std::lround (off / (q / 3.0)) * (q / 3);
            const int grid = std::abs (off - g3) < std::abs (off - g16) ? g3 : g16;
            h.offset = (int16_t) (grid + juce::jlimit (-maxDev, maxDev, off - grid));
        }
    }
}

// Separa el CSV respetando que no hay comillas en info.csv
juce::StringArray splitCsv (const juce::String& line)
{
    juce::StringArray a;
    a.addTokens (line, ",", "");
    return a;
}
} // namespace

int main (int argc, char* argv[])
{
    if (argc < 3)
    {
        std::cerr << "Uso: GrooveBuilder <carpeta groove> <grooves.bin>\n";
        return 1;
    }

    const auto cwd = juce::File::getCurrentWorkingDirectory();
    const auto root = cwd.getChildFile (argv[1]);
    juce::StringArray lines;
    root.getChildFile ("info.csv").readLines (lines);

    groove::Library lib;
    int skipped = 0;

    for (int i = 1; i < lines.size(); ++i)
    {
        auto c = splitCsv (lines[i]);
        if (c.size() < 8 || c[6] != "4-4")
            continue;

        const int style = mapStyle (c[3]);
        if (style < 0)
            continue;

        const bool isFill = c[5] == "fill";
        juce::MidiFile mf;
        juce::FileInputStream in (root.getChildFile (c[7]));
        if (! in.openedOk() || ! mf.readFrom (in))
        {
            ++skipped;
            continue;
        }

        const int ppq = mf.getTimeFormat();
        if (ppq <= 0)
        {
            ++skipped;
            continue;
        }

        groove::Groove g;
        g.name = c[3].toStdString();
        g.style = (groove::Style) style;
        g.isFill = isFill;
        g.bpm = c[4].getIntValue();

        // Todos los golpes de todas las pistas en ticks de la biblioteca
        constexpr int barTicks = groove::ticksPerBeat * 4;
        constexpr int grace = groove::ticksPerBeat / 8; // un fusa antes del compás cuenta para él
        const int maxBars = isFill ? 1 : 32;

        std::vector<std::vector<groove::Hit>> bars ((size_t) maxBars);
        for (int t = 0; t < mf.getNumTracks(); ++t)
            for (auto* ev : *mf.getTrack (t))
            {
                const auto& m = ev->message;
                if (! m.isNoteOn())
                    continue;
                const int piece = kit::pieceForGmdNote (m.getNoteNumber());
                if (piece < 0)
                    continue;

                const int tick = (int) std::lround (m.getTimeStamp() * groove::ticksPerBeat / ppq);
                const int bar = (tick + grace) / barTicks;
                if (bar >= maxBars)
                    continue;
                bars[(size_t) bar].push_back ({ (int16_t) (tick - bar * barTicks), (uint8_t) piece, m.getVelocity() });
            }

        // Quita compases finales vacíos o incompletos
        while (! bars.empty() && (bars.back().size() < 3 || (! isFill && bars.size() > 1
                                    && std::none_of (bars.back().begin(), bars.back().end(),
                                                     [] (auto& h) { return h.offset >= 3 * groove::ticksPerBeat; }))))
            bars.pop_back();

        if (bars.empty() || (! isFill && bars.size() < 4))
        {
            ++skipped;
            continue;
        }

        tighten (bars, g.bpm);
        for (auto& b : bars)
            std::sort (b.begin(), b.end(), [] (auto& x, auto& y) { return x.offset < y.offset; });
        g.bars = std::move (bars);
        lib.grooves.push_back (std::move (g));
    }

    juce::MemoryOutputStream out;
    lib.write (out);
    auto file = cwd.getChildFile (argv[2]);
    file.getParentDirectory().createDirectory();
    if (! file.replaceWithData (out.getData(), out.getDataSize()))
        return 1;

    int counts[groove::NumStyles][2] = {};
    for (auto& g : lib.grooves)
        counts[g.style][g.isFill ? 1 : 0]++;
    for (int s = 0; s < groove::NumStyles; ++s)
        std::cout << groove::styleNames[(size_t) s] << ": " << counts[s][0] << " grooves, " << counts[s][1] << " fills\n";
    std::cout << "Descartados: " << skipped << ", tamaño: " << out.getDataSize() / 1024 << " KB\n";
    return 0;
}
