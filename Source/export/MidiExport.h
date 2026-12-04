#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include "core/Performance.h"
#include "core/Kit.h"

// Exporta la interpretación a un .mid para arrastrarlo a Ableton.
// Notas General MIDI (Drum Rack), canal 10, con el timing y la velocity
// humanos tal cual: en Ableton no hay que cuantizar. La apertura del charles
// va en CC4 (la entiende el propio plugin; un Drum Rack la ignora).
namespace midiexport
{
inline constexpr int ticksPerQuarter = 960;

inline juce::MidiFile toMidiFile (const Performance& perf)
{
    juce::MidiMessageSequence seq;
    seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::lround (60'000'000.0 / perf.bpm)), 0);
    seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (perf.beatsPerBar, 4), 0);
    seq.addEvent (juce::MidiMessage::textMetaEvent (3, "Ghost Drummer"), 0);

    // El clip empieza en el compás de la toma: al soltarlo ahí, todo cae en su sitio
    const double origin = perf.firstBar * (double) perf.beatsPerBar;
    constexpr int channel = 10;
    constexpr double noteLength = 0.125; // fusa: los samples son one-shot

    int hatPedal = -1; // último CC4 escrito
    for (auto& h : perf.hits)
    {
        const double tick = juce::jmax (0.0, (h.beat - origin) * ticksPerQuarter);
        const auto vel = (juce::uint8) juce::jlimit (1, 127, (int) std::lround (h.velocity * 127.0f));
        const int note = kit::pieces[(size_t) h.piece].note;
        // Apertura del charles cerrado: CC4 (pedal del charles), solo cuando cambia
        if (h.piece == kit::HatClosed)
            if (const int cc = juce::jlimit (0, 127, (int) std::lround (h.openness * 127.0f)); cc != hatPedal)
            {
                seq.addEvent (juce::MidiMessage::controllerEvent (channel, 4, cc), tick);
                hatPedal = cc;
            }
        seq.addEvent (juce::MidiMessage::noteOn (channel, note, vel), tick);
        seq.addEvent (juce::MidiMessage::noteOff (channel, note), tick + noteLength * ticksPerQuarter);
    }
    seq.updateMatchedPairs();

    juce::MidiFile file;
    file.setTicksPerQuarterNote (ticksPerQuarter);
    file.addTrack (seq);
    return file;
}

inline bool writeFile (const Performance& perf, const juce::File& dest)
{
    auto midi = toMidiFile (perf);
    dest.deleteFile();
    juce::FileOutputStream out (dest);
    return out.openedOk() && midi.writeTo (out, 1);
}
} // namespace midiexport
