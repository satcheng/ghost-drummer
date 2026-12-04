#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

// Lo que toca la batería: golpes en tiempos (negras) desde el inicio de la
// canción en Ableton, ordenados. Lo generan el generador y lo leen el motor
// de reproducción, la vista y la exportación MIDI.
struct DrumHit
{
    double beat = 0.0;     // posición en negras desde el compás 1 de Ableton
    uint8_t piece = 0;     // kit::Piece
    float velocity = 0.0f; // 0..1
    float openness = 0.0f; // charles cerrado: 0 cerrado del todo .. 1 casi abierto (CC4 en el MIDI)
};

// Una sección de la canción tal y como se generó (para pintarla)
struct PerformedSection
{
    int firstBar = 0;
    int numBars = 0;
    std::string grooveName; // «estilo/groove» del dataset, «… (light)» o «tacet»: la interfaz lo traduce
    bool hasFill = false;
    bool hasCrash = false;
};

struct Performance
{
    std::vector<DrumHit> hits;
    std::vector<PerformedSection> sections;
    int firstBar = 0;          // compás de Ableton donde empieza el audio analizado (0 = compás 1)
    int numBars = 0;
    int beatsPerBar = 4;
    double bpm = 120.0;

    void sort()
    {
        std::stable_sort (hits.begin(), hits.end(), [] (const DrumHit& a, const DrumHit& b) { return a.beat < b.beat; });
    }

    // Primer golpe con beat >= b
    size_t firstHitAtOrAfter (double b) const
    {
        return (size_t) (std::lower_bound (hits.begin(), hits.end(), b,
                                           [] (const DrumHit& h, double x) { return h.beat < x; })
                         - hits.begin());
    }
};
