#pragma once
#include <juce_core/juce_core.h>
#include "groove/Pattern.h"
#include <array>
#include <cmath>
#include <string>
#include <vector>

// Resultado de analizar la toma. Todo va por compases y semicorcheas sobre
// el tempo de Ableton: la toma se grabó a ese tempo, así que no hace falta
// detectar el pulso, solo dónde caen los acentos.
inline constexpr int stepsPerBeat = 4;
inline constexpr int numBarFeatures = 12 + 8; // croma + bandas de energía
inline constexpr int wavePointsPerBar = 48;

enum class SectionRole : uint8_t { Intro, Verse, Chorus, Bridge, Other, Outro, Break, PreChorus };
inline constexpr int numSectionRoles = 8;

// Nombre en inglés: la interfaz lo traduce con i18n::tr y el chat lo usa tal cual
inline juce::String roleName (SectionRole r)
{
    switch (r)
    {
        case SectionRole::Intro:  return "Intro";
        case SectionRole::Verse:  return "Verse";
        case SectionRole::Chorus: return "Chorus";
        case SectionRole::Bridge: return "Bridge";
        case SectionRole::Outro:  return "Outro";
        case SectionRole::Break:  return "Break";
        case SectionRole::PreChorus: return "Pre-chorus";
        case SectionRole::Other:  return "Part";
        default:                  return "Part";
    }
}

struct Section
{
    int firstBar = 0;          // relativo al inicio de la toma
    int numBars = 0;
    int label = 0;             // secciones con el mismo label se repiten (A, B, C...)
    SectionRole role = SectionRole::Other;
    float energy = 0.0f;       // 0..1

    // Ajustes del usuario (o del agente); los valores iniciales los decide el análisis
    bool fill = true;          // fill en el último compás
    bool crash = true;         // crash al entrar
    float intensityOffset = 0.0f; // -0.5..0.5 sobre la intensidad global
};

// Cambio en un tramo concreto de la canción, encima de lo que genera la sección (lo pide el agente)
// CountIn y LeadIn van al final: los cambios guardados en sesiones anteriores conservan su número
enum class EditAction : uint8_t { Stop, Silence, KickOnly, CymbalsOnly, NoSnare, Crash, Fill, Dynamics, CountIn, LeadIn };
inline constexpr int numEditActions = 10;

// Nombre en inglés: lo usa el agente tal cual y la interfaz lo traduce con i18n::tr
inline juce::String editActionName (EditAction a)
{
    switch (a)
    {
        case EditAction::Stop:        return "stop";
        case EditAction::Silence:     return "silence";
        case EditAction::KickOnly:    return "kick_only";
        case EditAction::CymbalsOnly: return "cymbals_only";
        case EditAction::NoSnare:     return "no_snare";
        case EditAction::Crash:       return "crash";
        case EditAction::Fill:        return "fill";
        case EditAction::Dynamics:    return "dynamics";
        case EditAction::CountIn:     return "count_in";
        case EditAction::LeadIn:      return "lead_in";
        default:                      return "stop";
    }
}

struct Edit
{
    double fromBeat = 0.0;   // en negras desde el inicio de la toma
    double toBeat = 0.0;     // donde acaba (no incluido); en crash, igual a fromBeat
    EditAction action = EditAction::Stop;
    float amount = 0.0f;     // dynamics: -0.5..0.5 sobre el volumen del tramo
};

struct SongAnalysis
{
    juce::String fileName;
    double bpm = 120.0;
    int beatsPerBar = 4;
    double durationSeconds = 0.0;
    int numBars = 0;
    float timingOffsetMs = 0.0f;    // dónde toca la toma respecto al clic (negativo: por delante)

    std::vector<float> stepAccent;  // fuerza de ataque por semicorchea (0..1)
    std::vector<float> stepLow;     // ataque en graves (<150 Hz) por semicorchea (0..1)
    std::vector<float> barEnergy;   // energía por compás (0..1, relativa a la canción)
    std::vector<float> barLevelDb;  // RMS por compás en dBFS
    std::vector<std::array<float, numBarFeatures>> barFeatures;
    std::vector<float> wave;        // pico por punto, wavePointsPerBar por compás (0..1)
    std::vector<Section> sections;
    std::vector<Edit> edits;        // en el orden en que se pidieron; se aplican en ese orden
    bool structureFromMusician = false; // las secciones las dio el músico (por el agente), no el análisis
    std::vector<groove::Pattern> patterns; // los del agente: como mucho uno para la canción y uno por tipo de sección
    static constexpr int maxEdits = 200;

    // El patrón de las secciones de ese tipo: el suyo o, si no, el de toda la canción
    const groove::Pattern* patternFor (SectionRole role) const
    {
        const groove::Pattern* song = nullptr;
        for (auto& p : patterns)
        {
            if (p.part == (int) role)
                return &p;
            if (p.part == groove::Pattern::wholeSong)
                song = &p;
        }
        return song;
    }

    bool isValid() const { return numBars > 0 && (int) barEnergy.size() == numBars; }
    int stepsPerBar() const { return beatsPerBar * stepsPerBeat; }

    bool isSilentBar (int bar) const { return barLevelDb[(size_t) bar] < -50.0f; }

    // Intro, final y parones no llevan letra (no se repiten como partes de la canción)
    static bool hasLetter (SectionRole r) { return r != SectionRole::Intro && r != SectionRole::Outro && r != SectionRole::Break; }

    // Letra visible de una sección: «·» para intro y final, A, B, C... para el resto
    juce::String letterFor (const Section& s) const
    {
        if (! hasLetter (s.role))
            return juce::String::charToString (0x00B7);
        return juce::String::charToString ((juce::juce_wchar) ('A' + juce::jmin (s.label, 25)));
    }

    // ---- Persistencia (se guarda dentro del proyecto de Ableton) ----
    void write (juce::OutputStream& out) const
    {
        out.writeInt (6); // versión
        out.writeString (fileName);
        out.writeDouble (bpm);
        out.writeInt (beatsPerBar);
        out.writeDouble (durationSeconds);
        out.writeInt (numBars);
        out.writeFloat (timingOffsetMs);
        writeFloats (out, stepAccent);
        writeFloats (out, stepLow);
        writeFloats (out, barEnergy);
        writeFloats (out, barLevelDb);
        out.writeInt ((int) barFeatures.size());
        for (auto& f : barFeatures)
            for (auto x : f)
                out.writeFloat (x);
        writeFloats (out, wave);
        out.writeInt ((int) sections.size());
        for (auto& s : sections)
        {
            out.writeInt (s.firstBar);
            out.writeInt (s.numBars);
            out.writeInt (s.label);
            out.writeByte ((char) s.role);
            out.writeFloat (s.energy);
            out.writeBool (s.fill);
            out.writeBool (s.crash);
            out.writeFloat (s.intensityOffset);
        }
        out.writeInt ((int) edits.size());
        for (auto& e : edits)
        {
            out.writeDouble (e.fromBeat);
            out.writeDouble (e.toBeat);
            out.writeByte ((char) e.action);
            out.writeFloat (e.amount);
        }
        out.writeBool (structureFromMusician);
        out.writeInt ((int) patterns.size());
        for (auto& p : patterns)
            p.write (out);
        out.writeInt (endMarker);
    }

    // Lo que se lee viene del proyecto de Ableton, que puede ser ajeno: se valida todo lo que luego
    // se usa como índice y se limpian los valores no finitos.
    bool read (juce::InputStream& in)
    {
        // La 2 no guardaba el desfase; la 4 añade los cambios por tramos; la 5, de quién es la
        // estructura; la 6, los patrones del agente
        const int version = in.readInt();
        if (version < 2 || version > 6)
            return false;
        fileName = in.readString();
        bpm = in.readDouble();
        beatsPerBar = in.readInt();
        durationSeconds = in.readDouble();
        numBars = in.readInt();
        timingOffsetMs = version >= 3 ? juce::jlimit (-100.0f, 100.0f, in.readFloat()) : 0.0f;
        if (numBars < 1 || numBars > 10000 || beatsPerBar != 4 || ! std::isfinite (bpm) || bpm < 20.0 || bpm > 400.0
            || ! std::isfinite (durationSeconds) || durationSeconds < 0.0)
            return false;
        if (! readFloats (in, stepAccent) || ! readFloats (in, stepLow) || ! readFloats (in, barEnergy)
            || ! readFloats (in, barLevelDb))
            return false;
        const int nf = in.readInt();
        if (nf != numBars)
            return false;
        barFeatures.resize ((size_t) nf);
        for (auto& f : barFeatures)
            for (auto& x : f)
                x = finite (in.readFloat());
        if (! readFloats (in, wave))
            return false;
        const int ns = in.readInt();
        if (ns < 1 || ns > numBars)
            return false;
        sections.resize ((size_t) ns);
        for (auto& s : sections)
        {
            s.firstBar = in.readInt();
            s.numBars = in.readInt();
            s.label = in.readInt();
            s.role = (SectionRole) juce::jlimit (0, numSectionRoles - 1, (int) (unsigned char) in.readByte());
            s.energy = juce::jlimit (0.0f, 1.0f, finite (in.readFloat()));
            s.fill = in.readBool();
            s.crash = in.readBool();
            s.intensityOffset = juce::jlimit (-0.5f, 0.5f, finite (in.readFloat()));
        }
        edits.clear();
        if (version >= 4)
        {
            const int ne = in.readInt();
            if (ne < 0 || ne > maxEdits)
                return false;
            const double songBeats = numBars * (double) beatsPerBar;
            for (int i = 0; i < ne; ++i)
            {
                Edit e;
                e.fromBeat = in.readDouble();
                e.toBeat = in.readDouble();
                const int action = (int) (unsigned char) in.readByte();
                e.amount = juce::jlimit (-0.5f, 0.5f, finite (in.readFloat()));
                if (! std::isfinite (e.fromBeat) || ! std::isfinite (e.toBeat) || e.fromBeat < 0.0 || e.toBeat < e.fromBeat
                    || e.toBeat > songBeats || action >= numEditActions)
                    return false;
                e.action = (EditAction) action;
                edits.push_back (e);
            }
        }
        structureFromMusician = version >= 5 && in.readBool();
        patterns.clear();
        if (version >= 6)
        {
            const int np = in.readInt();
            if (np < 0 || np > numSectionRoles + 1)
                return false;
            for (int i = 0; i < np; ++i)
            {
                groove::Pattern p;
                if (! p.read (in, numSectionRoles))
                    return false;
                patterns.push_back (std::move (p));
            }
        }
        if (in.readInt() != endMarker)
            return false;

        // Secciones seguidas desde el compás 0 hasta el final, sin huecos ni solapes
        int next = 0;
        for (auto& s : sections)
        {
            if (s.firstBar != next || s.numBars < 1 || s.numBars > numBars - s.firstBar || s.label < 0 || s.label > 25)
                return false;
            next = s.firstBar + s.numBars;
        }
        if (next != numBars || (int) wave.size() != numBars * wavePointsPerBar)
            return false;
        return (int) barEnergy.size() == numBars && (int) barLevelDb.size() == numBars
            && (int) stepAccent.size() == numBars * stepsPerBar() && (int) stepLow.size() == numBars * stepsPerBar();
    }

private:
    static constexpr int endMarker = 0x44474541; // detecta datos truncados

    static void writeFloats (juce::OutputStream& out, const std::vector<float>& v)
    {
        out.writeInt ((int) v.size());
        for (auto x : v)
            out.writeFloat (x);
    }

    static bool readFloats (juce::InputStream& in, std::vector<float>& v)
    {
        const int n = in.readInt();
        if (n < 0 || n > 10'000'000)
            return false;
        v.resize ((size_t) n);
        for (auto& x : v)
            x = finite (in.readFloat());
        return true;
    }
    static float finite (float x) { return std::isfinite (x) ? x : 0.0f; }
};
