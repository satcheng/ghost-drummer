#pragma once
#include <juce_core/juce_core.h>
#include <cmath>
#include <optional>

// Posiciones en la canción como las dice un músico: en compases como los muestra Ableton
// («44», «44.3», «44.3.2»: compás, tiempo y semicorchea, desde 1) o en tiempo desde el inicio del
// arreglo («1:32», «1:32.5», «92s»). Todo se pasa a negras desde el compás 1 de Ableton. Tempo fijo.
namespace position
{
struct Parsed
{
    double beat = 0.0;
    bool wholeBar = false; // se dio solo el compás («44»)
};

inline std::optional<Parsed> parse (juce::String text, double bpm, int beatsPerBar)
{
    text = text.trim().toLowerCase();
    if (text.isEmpty() || text.length() > 32 || bpm <= 0.0)
        return std::nullopt;
    auto number = [] (const juce::String& s, double& out)
    {
        if (s.isEmpty() || ! s.containsOnly ("0123456789.") || s.indexOfChar ('.') != s.lastIndexOfChar ('.') || s == ".")
            return false;
        out = s.getDoubleValue();
        return std::isfinite (out);
    };

    // Tiempo: «m:ss(.d)» o «ss(.d)s»
    double seconds = -1.0;
    if (text.containsChar (':'))
    {
        double m = 0.0, s = 0.0;
        if (text.indexOfChar (':') != text.lastIndexOfChar (':') || ! number (text.upToFirstOccurrenceOf (":", false, false), m)
            || m != std::floor (m) || ! number (text.fromFirstOccurrenceOf (":", false, false), s) || s >= 60.0)
            return std::nullopt;
        seconds = m * 60.0 + s;
    }
    else if (text.endsWithChar ('s'))
    {
        if (! number (text.dropLastCharacters (1).trim(), seconds))
            return std::nullopt;
    }
    if (seconds >= 0.0)
        return Parsed { seconds * bpm / 60.0, false };

    // Compases: «compás[.tiempo[.semicorchea]]», enteros desde 1
    juce::StringArray parts;
    parts.addTokens (text, ".", "");
    if (parts.size() < 1 || parts.size() > 3)
        return std::nullopt;
    int v[3] = { 1, 1, 1 };
    for (int i = 0; i < parts.size(); ++i)
    {
        if (parts[i].isEmpty() || ! parts[i].containsOnly ("0123456789") || parts[i].length() > 6)
            return std::nullopt;
        v[i] = parts[i].getIntValue();
    }
    if (v[0] < 1 || v[1] < 1 || v[1] > beatsPerBar || v[2] < 1 || v[2] > 4)
        return std::nullopt;
    return Parsed { (v[0] - 1) * (double) beatsPerBar + (v[1] - 1) + (v[2] - 1) / 4.0, parts.size() == 1 };
}

// «44.3.1», como Ableton (a la semicorchea más cercana)
inline juce::String bars (double beat, int beatsPerBar)
{
    const auto sixteenths = (juce::int64) std::llround (beat * 4.0);
    const auto perBar = (juce::int64) beatsPerBar * 4;
    return juce::String (sixteenths / perBar + 1) + "." + juce::String ((sixteenths % perBar) / 4 + 1) + "." + juce::String (sixteenths % 4 + 1);
}

// «1:39.4»
inline juce::String time (double beat, double bpm)
{
    const double s = juce::jmax (0.0, beat * 60.0 / bpm);
    const auto tenths = (juce::int64) std::llround (s * 10.0);
    return juce::String (tenths / 600) + ":" + juce::String ((tenths / 10) % 60).paddedLeft ('0', 2) + "." + juce::String (tenths % 10);
}
} // namespace position
