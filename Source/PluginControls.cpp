#include "PluginProcessor.h"
#include <cmath>
#include <map>

// control::Controls: lo que un agente puede consultar y cambiar por MCP. Los valores se acotan a su
// rango. Hilo de mensajes. Lo lee un modelo, no el músico: va en inglés, sin traducir.

juce::var DrummerProcessor::describeSong()
{
    auto* song = new juce::DynamicObject();
    song->setProperty ("tempo_bpm", analysis.bpm);
    song->setProperty ("bars", analysis.numBars);
    song->setProperty ("take", analysis.fileName);
    song->setProperty ("take_offset_ms", analysis.timingOffsetMs);

    const auto p = currentParams();
    auto* globals = new juce::DynamicObject();
    globals->setProperty ("style", groove::styleNames[(size_t) p.style]);
    globals->setProperty ("intensity", p.intensity);
    globals->setProperty ("complexity", p.complexity);
    globals->setProperty ("feel", p.feelMs);
    globals->setProperty ("humanize", p.humanize);
    globals->setProperty ("follow", p.followAccents);
    globals->setProperty ("room", room->load());
    globals->setProperty ("volume", volumeDb->load());
    song->setProperty ("settings", juce::var (globals));

    juce::Array<juce::var> sections;
    for (size_t i = 0; i < analysis.sections.size(); ++i)
    {
        const auto& s = analysis.sections[i];
        auto* o = new juce::DynamicObject();
        o->setProperty ("index", (int) i);
        o->setProperty ("bars", juce::String (s.firstBar + 1) + "-" + juce::String (s.firstBar + s.numBars));
        o->setProperty ("role", roleName (s.role));
        o->setProperty ("letter", analysis.letterFor (s));
        o->setProperty ("energy_percent", juce::roundToInt (s.energy * 100.0f));
        o->setProperty ("fill", s.fill);
        o->setProperty ("crash", s.crash);
        o->setProperty ("intensity", s.intensityOffset);
        sections.add (juce::var (o));
    }
    song->setProperty ("sections", sections);
    if (analysis.sections.empty())
        song->setProperty ("notice", "No song yet: the musician has to pick the take's track in the plugin's Sidechain and play the song in Ableton from bar 1. It is analysed when playback stops.");
    return juce::var (song);
}

juce::String DrummerProcessor::setStyle (const juce::String& style)
{
    for (int i = 0; i < groove::NumStyles; ++i)
        if (style.equalsIgnoreCase (groove::styleNames[(size_t) i]))
        {
            auto* p = params.getParameter (paramid::style);
            p->setValueNotifyingHost (p->convertTo0to1 ((float) i));
            return {};
        }
    return "Unknown style: " + style;
}

juce::String DrummerProcessor::setGlobal (const juce::String& name, double value)
{
    static const std::map<juce::String, juce::String> ids {
        { "intensity", paramid::intensity }, { "complexity", paramid::complexity }, { "feel", paramid::feel }, { "humanize", paramid::humanize },
        { "follow", paramid::follow }, { "room", paramid::room }, { "volume", paramid::volume } };
    if (! std::isfinite (value))
        return "value must be a number";
    auto it = ids.find (name);
    if (it == ids.end())
        return "Unknown setting: " + name;
    auto* p = dynamic_cast<juce::RangedAudioParameter*> (params.getParameter (it->second));
    const auto range = p->getNormalisableRange();
    p->setValueNotifyingHost (p->convertTo0to1 (juce::jlimit (range.start, range.end, (float) value)));
    return {};
}

juce::String DrummerProcessor::setSection (int section, const juce::String& setting, double value)
{
    if (! juce::isPositiveAndBelow (section, (int) analysis.sections.size()))
        return "There is no section " + juce::String (section) + " (there are " + juce::String ((int) analysis.sections.size()) + ")";
    if (! std::isfinite (value))
        return "value must be a number";
    if (setting == "fill")
        setSectionFill (section, value > 0.5);
    else if (setting == "crash")
        setSectionCrash (section, value > 0.5);
    else if (setting == "intensity")
        setSectionIntensity (section, (float) value);
    else
        return "Unknown section setting: " + setting;
    return {};
}

juce::String DrummerProcessor::newVariation()
{
    if (! analysis.isValid())
        return "There is no song yet";
    regenerate (true);
    return {};
}
