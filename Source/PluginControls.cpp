#include "PluginProcessor.h"
#include <cmath>
#include <map>

// control::Controls: lo que el chat (y el MCP) pueden consultar y cambiar. Mismos ajustes que el
// panel; los valores se acotan a su rango. Hilo de mensajes.

juce::var DrummerProcessor::describeSong()
{
    auto* song = new juce::DynamicObject();
    song->setProperty ("tempo_bpm", analysis.bpm);
    song->setProperty ("compases", analysis.numBars);
    song->setProperty ("toma", analysis.fileName);
    song->setProperty ("desfase_de_la_toma_ms", analysis.timingOffsetMs);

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
    song->setProperty ("ajustes", juce::var (globals));

    juce::Array<juce::var> sections;
    for (size_t i = 0; i < analysis.sections.size(); ++i)
    {
        const auto& s = analysis.sections[i];
        auto* o = new juce::DynamicObject();
        o->setProperty ("indice", (int) i);
        o->setProperty ("compases", juce::String (s.firstBar + 1) + "-" + juce::String (s.firstBar + s.numBars));
        o->setProperty ("papel", roleName (s.role));
        o->setProperty ("letra", analysis.letterFor (s));
        o->setProperty ("energia", juce::roundToInt (s.energy * 100.0f));
        o->setProperty ("fill", s.fill);
        o->setProperty ("crash", s.crash);
        o->setProperty ("intensity", s.intensityOffset);
        sections.add (juce::var (o));
    }
    song->setProperty ("secciones", sections);
    if (analysis.sections.empty())
        song->setProperty ("aviso", juce::String::fromUTF8 ("Todavía no hay toma analizada: el músico tiene que cargar un audio y pulsar Analizar."));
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
    return "Estilo desconocido: " + style;
}

juce::String DrummerProcessor::setGlobal (const juce::String& name, double value)
{
    static const std::map<juce::String, juce::String> ids {
        { "intensity", paramid::intensity }, { "complexity", paramid::complexity }, { "feel", paramid::feel }, { "humanize", paramid::humanize },
        { "follow", paramid::follow }, { "room", paramid::room }, { "volume", paramid::volume } };
    if (! std::isfinite (value))
        return juce::String::fromUTF8 ("El valor tiene que ser un número");
    auto it = ids.find (name);
    if (it == ids.end())
        return juce::String::fromUTF8 ("Parámetro desconocido: ") + name;
    auto* p = dynamic_cast<juce::RangedAudioParameter*> (params.getParameter (it->second));
    const auto range = p->getNormalisableRange();
    p->setValueNotifyingHost (p->convertTo0to1 (juce::jlimit (range.start, range.end, (float) value)));
    return {};
}

juce::String DrummerProcessor::setSection (int section, const juce::String& setting, double value)
{
    if (! juce::isPositiveAndBelow (section, (int) analysis.sections.size()))
        return juce::String::fromUTF8 ("No existe la sección ") + juce::String (section) + juce::String::fromUTF8 (" (hay ")
               + juce::String ((int) analysis.sections.size()) + ")";
    if (! std::isfinite (value))
        return juce::String::fromUTF8 ("El valor tiene que ser un número");
    if (setting == "fill")
        setSectionFill (section, value > 0.5);
    else if (setting == "crash")
        setSectionCrash (section, value > 0.5);
    else if (setting == "intensity")
        setSectionIntensity (section, (float) value);
    else
        return "Ajuste desconocido: " + setting;
    return {};
}
