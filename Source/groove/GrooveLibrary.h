#pragma once
#include <juce_core/juce_core.h>
#include "core/Kit.h"
#include <array>
#include <string>
#include <vector>

// Biblioteca de grooves sacada del Groove MIDI Dataset: interpretaciones reales
// partidas en compases de 4/4, con su microtiming y velocity originales.
namespace groove
{
inline constexpr int ticksPerBeat = 480;
inline constexpr int barTicks = ticksPerBeat * 4;

enum Style : uint8_t { Rock, Pop, Funk, HipHop, Latin, Shuffle, NumStyles };
inline constexpr std::array<const char*, NumStyles> styleNames { "Rock", "Pop", "Funk", "Hip-hop", "Latino", "Shuffle" };

struct Hit
{
    int16_t offset;   // ticks desde el inicio del compás (puede ser algo negativo: golpe adelantado)
    uint8_t piece;    // kit::Piece
    uint8_t velocity; // 1..127
};

struct Groove
{
    std::string name;            // estilo original del dataset, p. ej. "rock/indie"
    Style style = Rock;
    bool isFill = false;
    int bpm = 120;
    std::vector<std::vector<Hit>> bars;

    // Calculados al cargar
    float loudness = 0.0f;       // velocity media ponderada por golpes (0..1)
    float density = 0.0f;        // golpes por compás
    bool usesRide = false;
    float timeKeepersPerBar = 0.0f; // golpes de hi-hat, ride o crash por compás
    float tomsPerBar = 0.0f;
    float backbeat = 0.0f;         // proporción de compases con caja en 2 y 4
    std::vector<int> steadyBars;   // compases de groove (sin fills camuflados), del 1 en adelante
};

struct Library
{
    std::vector<Groove> grooves;

    void write (juce::OutputStream& out) const
    {
        out.write ("DGGL", 4);
        out.writeShort (1); // versión
        out.writeInt ((int) grooves.size());
        for (auto& g : grooves)
        {
            out.writeString (juce::String (g.name));
            out.writeByte ((char) g.style);
            out.writeBool (g.isFill);
            out.writeShort ((short) g.bpm);
            out.writeShort ((short) g.bars.size());
            for (auto& bar : g.bars)
            {
                out.writeShort ((short) bar.size());
                for (auto& h : bar)
                {
                    out.writeShort (h.offset);
                    out.writeByte ((char) h.piece);
                    out.writeByte ((char) h.velocity);
                }
            }
        }
    }

    bool read (juce::InputStream& in)
    {
        char magic[4] {};
        if (in.read (magic, 4) != 4 || std::string (magic, 4) != "DGGL" || in.readShort() != 1)
            return false;

        const int n = in.readInt();
        if (n < 0 || n > 100000)
            return false;

        grooves.clear();
        grooves.reserve ((size_t) n);
        for (int i = 0; i < n && ! in.isExhausted(); ++i)
        {
            Groove g;
            g.name = in.readString().toStdString();
            g.style = (Style) juce::jlimit (0, NumStyles - 1, (int) in.readByte());
            g.isFill = in.readBool();
            g.bpm = in.readShort();
            const int numBars = in.readShort();
            for (int b = 0; b < numBars; ++b)
            {
                std::vector<Hit> bar ((size_t) juce::jmax (0, (int) in.readShort()));
                for (auto& h : bar)
                {
                    h.offset = in.readShort();
                    h.piece = (uint8_t) in.readByte();
                    h.velocity = (uint8_t) in.readByte();
                }
                g.bars.push_back (std::move (bar));
            }
            computeStats (g);
            grooves.push_back (std::move (g));
        }
        return (int) grooves.size() == n;
    }

    static void computeStats (Groove& g)
    {
        double vel = 0.0;
        size_t hits = 0;
        for (auto& bar : g.bars)
            for (auto& h : bar)
            {
                vel += h.velocity / 127.0;
                ++hits;
                g.usesRide |= (h.piece == kit::Ride || h.piece == kit::RideBell);
                if (kit::isTimeKeeper (h.piece) || h.piece == kit::Crash)
                    g.timeKeepersPerBar += 1.0f;
                if (kit::isTom (h.piece))
                    g.tomsPerBar += 1.0f;
            }
        g.loudness = hits > 0 ? (float) (vel / (double) hits) : 0.0f;
        g.density = g.bars.empty() ? 0.0f : (float) hits / (float) g.bars.size();
        if (! g.bars.empty())
        {
            g.timeKeepersPerBar /= (float) g.bars.size();
            g.tomsPerBar /= (float) g.bars.size();
        }

        // Caja en 2 y 4, y compases "estables": sin toms ni mucha más densidad que la mediana
        std::vector<size_t> sizes;
        for (auto& bar : g.bars)
            sizes.push_back (bar.size());
        std::sort (sizes.begin(), sizes.end());
        const float median = sizes.empty() ? 0.0f : (float) sizes[sizes.size() / 2];
        int backbeatBars = 0;
        g.steadyBars.clear();
        for (int b = 0; b < (int) g.bars.size(); ++b)
        {
            const auto& bar = g.bars[(size_t) b];
            auto snareNear = [&] (int beat)
            {
                return std::any_of (bar.begin(), bar.end(), [&] (auto& h)
                    { return h.piece == kit::Snare && h.velocity > 50 && std::abs (h.offset - beat * ticksPerBeat) < ticksPerBeat / 6; });
            };
            if (snareNear (1) && snareNear (3))
                ++backbeatBars;
            const bool toms = std::any_of (bar.begin(), bar.end(), [] (auto& h) { return kit::isTom (h.piece); });
            // Platos regulares: si el groove marca el tiempo con platos, el compás también (sin huecos raros)
            const auto keepers = std::count_if (bar.begin(), bar.end(), [] (auto& h) { return kit::isTimeKeeper (h.piece) || h.piece == kit::Crash; });
            const bool steadyTime = g.timeKeepersPerBar < 4.0f || keepers >= 4;
            if (b > 0 && ! toms && steadyTime && (float) bar.size() <= median * 1.4f + 1.0f && bar.size() >= 3)
                g.steadyBars.push_back (b);
        }
        g.backbeat = g.bars.empty() ? 0.0f : (float) backbeatBars / (float) g.bars.size();
        if (g.steadyBars.empty())
            for (int b = g.bars.size() > 1 ? 1 : 0; b < (int) g.bars.size(); ++b)
                g.steadyBars.push_back (b);
    }
};
} // namespace groove
