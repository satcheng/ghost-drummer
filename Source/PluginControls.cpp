#include "PluginProcessor.h"
#include "control/Position.h"
#include "i18n/Strings.h"
#include "ui/EditLabel.h"
#include "analysis/Structure.h"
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
    const double origin = currentParams().firstBar * (double) analysis.beatsPerBar; // compás 1 de la toma en Ableton
    if (analysis.isValid())
        song->setProperty ("song_end", position::time (origin + analysis.numBars * analysis.beatsPerBar, analysis.bpm));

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
    globals->setProperty ("kick", kickDb->load());
    globals->setProperty ("snare", snareDb->load());
    globals->setProperty ("hihat", hihatDb->load());
    globals->setProperty ("toms", tomsDb->load());
    globals->setProperty ("cymbals", cymbalsDb->load());
    globals->setProperty ("compression", compression->load());
    globals->setProperty ("brightness", brightnessDb->load());
    song->setProperty ("settings", juce::var (globals));

    juce::Array<juce::var> sections;
    for (size_t i = 0; i < analysis.sections.size(); ++i)
    {
        const auto& s = analysis.sections[i];
        auto* o = new juce::DynamicObject();
        o->setProperty ("index", (int) i);
        const int first = currentParams().firstBar + s.firstBar;
        o->setProperty ("bars", juce::String (first + 1) + "-" + juce::String (first + s.numBars));
        o->setProperty ("time", position::time (first * (double) analysis.beatsPerBar, analysis.bpm) + "-"
                                    + position::time ((first + s.numBars) * (double) analysis.beatsPerBar, analysis.bpm));
        o->setProperty ("role", roleName (s.role));
        o->setProperty ("letter", analysis.letterFor (s));
        o->setProperty ("energy_percent", juce::roundToInt (s.energy * 100.0f));
        o->setProperty ("fill", s.fill);
        o->setProperty ("crash", s.crash);
        o->setProperty ("intensity", s.intensityOffset);
        sections.add (juce::var (o));
    }
    song->setProperty ("sections", sections);
    song->setProperty ("structure", analysis.structureFromMusician ? "set by the musician" : "detected automatically (a first guess: ask the musician if it sounds wrong)");

    juce::Array<juce::var> edits;
    for (size_t i = 0; i < analysis.edits.size(); ++i)
    {
        const auto& e = analysis.edits[i];
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", (int) i);
        o->setProperty ("action", e.action == EditAction::Dynamics ? juce::String (e.amount >= 0.0f ? "louder" : "softer") : editActionName (e.action));
        o->setProperty ("from", position::bars (origin + e.fromBeat, analysis.beatsPerBar) + " (" + position::time (origin + e.fromBeat, analysis.bpm) + ")");
        if (e.toBeat > e.fromBeat)
            o->setProperty ("to", position::bars (origin + e.toBeat, analysis.beatsPerBar) + " (" + position::time (origin + e.toBeat, analysis.bpm) + ")");
        if (e.action == EditAction::Dynamics)
            o->setProperty ("amount", std::abs (e.amount));
        edits.add (juce::var (o));
    }
    song->setProperty ("edits", edits);

    juce::Array<juce::var> patterns;
    for (auto& pt : analysis.patterns)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("part", patternPartName (pt.part));
        o->setProperty ("steps_per_bar", pt.stepsPerBar);
        o->setProperty ("bars", pt.numBars);
        for (auto& [piece, steps] : pt.rows)
            o->setProperty (groove::patternPieceNames[piece], juce::String (steps));
        patterns.add (juce::var (o));
    }
    song->setProperty ("patterns", patterns);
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
            noteAgent (i18n::tr ("Style: %1", groove::styleNames[(size_t) i]));
            return {};
        }
    return "Unknown style: " + style;
}

juce::String DrummerProcessor::setGlobal (const juce::String& name, double value)
{
    static const std::map<juce::String, juce::String> ids {
        { "intensity", paramid::intensity }, { "complexity", paramid::complexity }, { "feel", paramid::feel }, { "humanize", paramid::humanize },
        { "follow", paramid::follow }, { "room", paramid::room }, { "volume", paramid::volume },
        { "kick", paramid::kick }, { "snare", paramid::snare }, { "hihat", paramid::hihat }, { "toms", paramid::toms },
        { "cymbals", paramid::cymbals }, { "compression", paramid::compression }, { "brightness", paramid::brightness } };
    if (! std::isfinite (value))
        return "value must be a number";
    auto it = ids.find (name);
    if (it == ids.end())
        return "Unknown setting: " + name;
    auto* p = dynamic_cast<juce::RangedAudioParameter*> (params.getParameter (it->second));
    const auto range = p->getNormalisableRange();
    p->setValueNotifyingHost (p->convertTo0to1 (juce::jlimit (range.start, range.end, (float) value)));
    static const std::map<juce::String, juce::String> labels {
        { "intensity", i18n::tr ("Intensity") }, { "complexity", i18n::tr ("Complexity") }, { "feel", i18n::tr ("Feel") },
        { "humanize", i18n::tr ("Humanize") }, { "follow", i18n::tr ("Follow accents") }, { "room", i18n::tr ("Room") },
        { "volume", i18n::tr ("Volume") }, { "kick", i18n::tr ("Kick") }, { "snare", i18n::tr ("Snare") },
        { "hihat", i18n::tr ("Hi-hat") }, { "toms", i18n::tr ("Toms") }, { "cymbals", i18n::tr ("Cymbals") },
        { "compression", i18n::tr ("Compression") }, { "brightness", i18n::tr ("Brightness") } };
    noteAgent (labels.at (name) + ": " + p->getCurrentValueAsText());
    return {};
}

juce::String DrummerProcessor::setSection (int section, const juce::String& setting, double value)
{
    if (! juce::isPositiveAndBelow (section, (int) analysis.sections.size()))
        return "There is no section " + juce::String (section) + " (there are " + juce::String ((int) analysis.sections.size()) + ")";
    if (! std::isfinite (value))
        return "value must be a number";
    const auto& s = analysis.sections[(size_t) section];
    juce::String note;
    if (setting == "fill")
    {
        setSectionFill (section, value > 0.5);
        note = value > 0.5 ? i18n::tr ("Fill at the end of %1", sectionName (section)) : i18n::tr ("No fill at the end of %1", sectionName (section));
    }
    else if (setting == "crash")
    {
        setSectionCrash (section, value > 0.5);
        note = value > 0.5 ? i18n::tr ("Crash entering %1", sectionName (section)) : i18n::tr ("No crash entering %1", sectionName (section));
    }
    else if (setting == "intensity")
    {
        setSectionIntensity (section, (float) value);
        note = i18n::tr ("Intensity %1 in %2", juce::String (s.intensityOffset >= 0.0f ? "+" : "") + juce::String (s.intensityOffset, 2), sectionName (section));
    }
    else
        return "Unknown section setting: " + setting;
    noteAgent (note, s.firstBar, s.firstBar + s.numBars);
    return {};
}

juce::String DrummerProcessor::newVariation()
{
    if (! analysis.isValid())
        return "There is no song yet";
    regenerate (true);
    noteAgent (i18n::tr ("New variation"));
    return {};
}

juce::var DrummerProcessor::editRange (const juce::String& actionName, const juce::String& fromText, const juce::String& toText, double amount)
{
    auto result = [] (const char* key, const juce::String& text)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty (key, text);
        return juce::var (o);
    };
    if (! analysis.isValid())
        return result ("error", "There is no song yet");
    if ((int) analysis.edits.size() >= SongAnalysis::maxEdits)
        return result ("error", "Too many edits: remove some first");

    static const std::map<juce::String, EditAction> actions {
        { "stop", EditAction::Stop }, { "silence", EditAction::Silence }, { "kick_only", EditAction::KickOnly },
        { "cymbals_only", EditAction::CymbalsOnly }, { "no_snare", EditAction::NoSnare }, { "crash", EditAction::Crash },
        { "fill", EditAction::Fill }, { "louder", EditAction::Dynamics }, { "softer", EditAction::Dynamics },
        { "count_in", EditAction::CountIn }, { "lead_in", EditAction::LeadIn } };
    const auto it = actions.find (actionName);
    if (it == actions.end())
        return result ("error", "Unknown action: " + actionName);

    const int bpb = analysis.beatsPerBar;
    const auto from = position::parse (fromText, analysis.bpm, bpb);
    if (! from)
        return result ("error", "Can't read the position '" + fromText + "': use bars like 44, 44.3 or 44.3.2, or time like 1:32, 1:32.5 or 92s");

    Edit e;
    e.action = it->second;
    const double origin = currentParams().firstBar * (double) bpb;
    e.fromBeat = from->beat - origin;
    if (e.action == EditAction::Crash)
        e.toBeat = e.fromBeat;
    else if (toText.trim().isEmpty())
        e.toBeat = (std::floor (e.fromBeat / bpb + 1e-9) + 1.0) * bpb; // hasta el final de ese compás
    else
    {
        const auto to = position::parse (toText, analysis.bpm, bpb);
        if (! to)
            return result ("error", "Can't read the position '" + toText + "'");
        // Como el final de un loop en Ableton: «46» acaba donde empieza el compás 46
        e.toBeat = to->beat - origin;
    }
    // Las posiciones en tiempo se ajustan a la semicorchea más cercana
    e.fromBeat = std::round (e.fromBeat * 4.0) / 4.0;
    e.toBeat = std::round (e.toBeat * 4.0) / 4.0;

    const double songBeats = analysis.numBars * (double) bpb;
    if (e.fromBeat < 0.0 || e.fromBeat >= songBeats)
        return result ("error", "That position is outside the song: it goes from " + position::bars (origin, bpb) + " (" + position::time (origin, analysis.bpm)
                                    + ") to " + position::bars (origin + songBeats, bpb) + " (" + position::time (origin + songBeats, analysis.bpm) + ")");
    e.toBeat = juce::jmin (e.toBeat, songBeats);
    if (e.action != EditAction::Crash && e.toBeat <= e.fromBeat)
        return result ("error", "The end has to come after the start");
    if (e.action == EditAction::Dynamics)
    {
        const double size = std::isfinite (amount) && amount > 0.0 ? juce::jlimit (0.05, 0.5, amount) : 0.25;
        e.amount = (float) (actionName == "softer" ? -size : size);
    }

    analysis.edits.push_back (e);
    regenerate (false);

    const auto where = e.action == EditAction::Crash
        ? position::bars (origin + e.fromBeat, bpb) + " (" + position::time (origin + e.fromBeat, analysis.bpm) + ")"
        : position::bars (origin + e.fromBeat, bpb) + " - " + position::bars (origin + e.toBeat, bpb) + " (" + position::time (origin + e.fromBeat, analysis.bpm)
              + " - " + position::time (origin + e.toBeat, analysis.bpm) + ")";
    const auto uiWhere = e.action == EditAction::Crash ? position::time (origin + e.fromBeat, analysis.bpm)
                                                       : position::time (origin + e.fromBeat, analysis.bpm) + " - " + position::time (origin + e.toBeat, analysis.bpm);
    noteAgent (i18n::tr ("%1 \xc2\xb7 %2", editLabel (e), uiWhere), e.fromBeat / bpb, juce::jmax (e.toBeat, e.fromBeat + 0.25) / bpb);
    return result ("done", "Edit " + juce::String ((int) analysis.edits.size() - 1) + ": " + actionName + " at " + where);
}

juce::String DrummerProcessor::removeEdit (int id)
{
    if (id == -1)
    {
        analysis.edits.clear();
        regenerate (false);
        noteAgent (i18n::tr ("All edits removed"));
        return {};
    }
    if (! juce::isPositiveAndBelow (id, (int) analysis.edits.size()))
        return "There is no edit " + juce::String (id) + " (there are " + juce::String ((int) analysis.edits.size()) + ")";
    const auto e = analysis.edits[(size_t) id];
    analysis.edits.erase (analysis.edits.begin() + id);
    regenerate (false);
    noteAgent (i18n::tr ("Edit removed"), e.fromBeat / analysis.beatsPerBar, juce::jmax (e.toBeat, e.fromBeat + 0.25) / analysis.beatsPerBar);
    return {};
}

namespace
{
const std::map<juce::String, SectionRole>& roleIds()
{
    static const std::map<juce::String, SectionRole> roles {
        { "intro", SectionRole::Intro }, { "verse", SectionRole::Verse }, { "pre_chorus", SectionRole::PreChorus },
        { "chorus", SectionRole::Chorus }, { "bridge", SectionRole::Bridge }, { "solo", SectionRole::Other },
        { "outro", SectionRole::Outro }, { "break", SectionRole::Break } };
    return roles;
}

juce::var outcome (const char* key, const juce::String& text)
{
    auto* o = new juce::DynamicObject();
    o->setProperty (key, text);
    return juce::var (o);
}
} // namespace

juce::String DrummerProcessor::describeSections() const
{
    juce::StringArray parts;
    const int bpb = analysis.beatsPerBar;
    for (auto& s : analysis.sections)
    {
        const int first = currentParams().firstBar + s.firstBar;
        parts.add (roleName (s.role) + " " + juce::String (first + 1) + "-" + juce::String (first + s.numBars) + " ("
                   + position::time (first * (double) bpb, analysis.bpm) + ")");
    }
    return parts.joinIntoString (", ");
}

juce::var DrummerProcessor::setPart (const juce::String& roleText, const juce::String& fromText, const juce::String& toText)
{
    if (! analysis.isValid())
        return outcome ("error", "There is no song yet");
    const auto role = roleIds().find (roleText);
    if (role == roleIds().end())
        return outcome ("error", "Unknown role: " + roleText);
    const int bpb = analysis.beatsPerBar;
    const double origin = currentParams().firstBar * (double) bpb;
    auto barOf = [&] (const juce::String& text, int& bar)
    {
        const auto at = position::parse (text, analysis.bpm, bpb);
        if (! at)
            return false;
        bar = (int) std::lround ((at->beat - origin) / bpb); // las partes empiezan en un compás: el más cercano
        return true;
    };
    int from = 0, to = -1;
    if (! barOf (fromText, from))
        return outcome ("error", "Can't read the position '" + fromText + "': use bars like 44 or time like 1:32");
    if (toText.trim().isNotEmpty() && ! barOf (toText, to))
        return outcome ("error", "Can't read the position '" + toText + "'");
    if (from < 0 || from >= analysis.numBars)
        return outcome ("error", "'" + fromText + "' is outside the song, which ends at bar " + juce::String (currentParams().firstBar + analysis.numBars + 1)
                                     + " (" + position::time (origin + analysis.numBars * (double) bpb, analysis.bpm) + ")");
    if (to >= 0 && to <= from)
        return outcome ("error", "The end has to be at least a bar after the start");

    structure::setPart (analysis, from, to, role->second);
    regenerate (false);
    for (auto& s : analysis.sections)
        if (s.firstBar == from)
            noteAgent (i18n::tr ("%1 in %2", i18n::tr (roleName (s.role)), sectionName ((int) (&s - analysis.sections.data()))), s.firstBar, s.firstBar + s.numBars);
    return outcome ("done", "Structure now: " + describeSections() + ". The other parts and their settings are kept.");
}

juce::var DrummerProcessor::setStructure (const juce::var& list)
{
    const auto& result = outcome;
    if (! analysis.isValid())
        return result ("error", "There is no song yet");
    if (! list.isArray() || list.size() < 1 || list.size() > 64)
        return result ("error", "sections must be a list of 1 to 64 parts");

    const auto& roles = roleIds();
    const int bpb = analysis.beatsPerBar;
    const double origin = currentParams().firstBar * (double) bpb;
    std::vector<std::pair<int, SectionRole>> starts;
    for (auto& item : *list.getArray())
    {
        if (! item.isObject() || ! item["start"].isString() || ! item["role"].isString())
            return result ("error", "each part needs start (a position string) and role");
        const auto role = roles.find (item["role"].toString());
        if (role == roles.end())
            return result ("error", "Unknown role: " + item["role"].toString());
        const auto at = position::parse (item["start"].toString(), analysis.bpm, bpb);
        if (! at)
            return result ("error", "Can't read the position '" + item["start"].toString() + "': use bars like 44 or time like 1:32");
        // Las partes empiezan en un compás: el más cercano
        const int bar = (int) std::lround ((at->beat - origin) / bpb);
        if (bar < 0 || bar >= analysis.numBars)
            return result ("error", "'" + item["start"].toString() + "' is outside the song: it goes from bar " + juce::String (currentParams().firstBar + 1)
                                        + " (0:00) to " + juce::String (currentParams().firstBar + analysis.numBars + 1) + " ("
                                        + position::time (origin + analysis.numBars * (double) bpb, analysis.bpm) + ")");
        if (! starts.empty() && bar <= starts.back().first)
            return result ("error", "Parts have to be in order and at least a bar long: '" + item["start"].toString() + "' starts at bar "
                                        + juce::String (currentParams().firstBar + bar + 1) + ", not after the previous part");
        starts.push_back ({ bar, role->second });
    }
    juce::String note;
    if (starts.front().first > 0) // lo de antes de la primera parte que se nombra es la intro
    {
        starts.insert (starts.begin(), { 0, SectionRole::Intro });
        note = " The bars before the first part are an intro.";
    }

    structure::setSections (analysis, starts);
    regenerate (false);
    noteAgent (i18n::tr ("New structure: %1 parts", (int) analysis.sections.size()), 0.0, analysis.numBars);

    return result ("done", "Structure set, in bars: " + describeSections() + "." + note
                               + " Section settings went back to their defaults; edits are kept.");
}

juce::String DrummerProcessor::useDetectedStructure()
{
    if (! analysis.isValid())
        return "There is no song yet";
    structure::detectSections (analysis);
    regenerate (false);
    noteAgent (i18n::tr ("Detected structure"), 0.0, analysis.numBars);
    return {};
}

void DrummerProcessor::noteAgent (const juce::String& text, double fromBar, double toBar)
{
    agentNote.text = text;
    agentNote.fromBar = fromBar;
    agentNote.toBar = toBar;
    ++agentNote.serial;
    sendChangeMessage();
}

juce::String DrummerProcessor::sectionName (int section) const
{
    const auto& s = analysis.sections[(size_t) section];
    const int first = currentParams().firstBar + s.firstBar;
    return i18n::tr ("bars %1-%2", first + 1, first + s.numBars);
}

juce::String DrummerProcessor::patternPartName (int part)
{
    if (part == groove::Pattern::wholeSong)
        return "song";
    for (auto& [name, role] : roleIds())
        if ((int) role == part)
            return name;
    return "song";
}

juce::var DrummerProcessor::setPattern (const juce::String& partText, const juce::var& rows)
{
    if (! analysis.isValid())
        return outcome ("error", "There is no song yet");
    int part = groove::Pattern::wholeSong;
    if (partText != "song")
    {
        const auto it = roleIds().find (partText);
        if (it == roleIds().end())
            return outcome ("error", "Unknown part: " + partText + ". Use song or a role: intro, verse, pre_chorus, chorus, bridge, solo, outro, break");
        part = (int) it->second;
    }
    auto* o = rows.getDynamicObject();
    if (o == nullptr)
        return outcome ("error", "Give the pattern as one string per piece");
    juce::String error;
    auto pattern = groove::parsePattern (o->getProperties(), error);
    if (! pattern)
        return outcome ("error", error);
    pattern->part = part;

    // Uno por sitio: el nuevo sustituye al que hubiera
    auto& list = analysis.patterns;
    list.erase (std::remove_if (list.begin(), list.end(), [part] (auto& p) { return p.part == part; }), list.end());
    list.push_back (*pattern);
    regenerate (false);

    int sections = 0;
    for (auto& s : analysis.sections)
        sections += analysis.patternFor (s.role) == &list.back() ? 1 : 0;
    const auto where = part == groove::Pattern::wholeSong ? juce::String ("the whole song") : "every " + partText;
    noteAgent (part == groove::Pattern::wholeSong ? i18n::tr ("Own pattern in the whole song")
                                                  : i18n::tr ("Own pattern in %1", i18n::tr (roleName ((SectionRole) part))));
    auto done = "Pattern set for " + where + " (" + juce::String (pattern->numBars) + (pattern->numBars == 1 ? " bar" : " bars") + " of "
              + juce::String (pattern->stepsPerBar) + " steps); it plays in " + juce::String (sections) + " of "
              + juce::String ((int) analysis.sections.size()) + " sections";
    if (sections == 0)
        done << ". No section has that role yet: check the structure with get_song";
    return outcome ("done", done);
}

juce::String DrummerProcessor::removePattern (const juce::String& partText)
{
    auto& list = analysis.patterns;
    if (partText.isEmpty())
        list.clear();
    else
    {
        const auto it = roleIds().find (partText);
        const int part = partText == "song" ? groove::Pattern::wholeSong : it != roleIds().end() ? (int) it->second : -2;
        const auto before = list.size();
        list.erase (std::remove_if (list.begin(), list.end(), [part] (auto& p) { return p.part == part; }), list.end());
        if (list.size() == before)
            return "There is no pattern for " + partText;
    }
    regenerate (false);
    noteAgent (i18n::tr ("Back to the style's groove"));
    return {};
}
