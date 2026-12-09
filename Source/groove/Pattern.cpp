#include "Pattern.h"

namespace groove
{
namespace
{
// Los pasos tal como los guarda el patrón; "" si hay algún carácter que no es de la notación.
// Los espacios y '|' solo separan para leerlo mejor; '-' es otro silencio.
std::string normalise (const juce::String& text)
{
    std::string out;
    for (auto c : text)
    {
        if (c == ' ' || c == '|')
            continue;
        if (c == 'X' || c == 'x' || c == 'o' || c == '.')
            out += (char) c;
        else if (c == '-')
            out += '.';
        else
            return {};
    }
    return out;
}

bool validLength (size_t length, int& stepsPerBar, int& numBars)
{
    for (int steps : { 16, 12 })
        for (int bars : { 1, 2 })
            if ((int) length == steps * bars)
            {
                stepsPerBar = steps;
                numBars = bars;
                return true;
            }
    return false;
}
} // namespace

std::vector<Hit> Pattern::bar (int index) const
{
    std::vector<Hit> hits;
    const int first = (index % numBars) * stepsPerBar;
    for (auto& [piece, steps] : rows)
        for (int k = 0; k < stepsPerBar; ++k)
        {
            const char c = steps[(size_t) (first + k)];
            if (c == '.')
                continue;
            const int velocity = c == 'X' ? 118 : c == 'x' ? 96 : 38;
            hits.push_back ({ (int16_t) (k * barTicks / stepsPerBar), piece, (uint8_t) velocity });
        }
    return hits;
}

void Pattern::write (juce::OutputStream& out) const
{
    out.writeInt (part);
    out.writeByte ((char) rows.size());
    for (auto& [piece, steps] : rows)
    {
        out.writeByte ((char) piece);
        out.writeString (juce::String (steps));
    }
}

bool Pattern::read (juce::InputStream& in, int numParts)
{
    part = in.readInt();
    const int n = (int) (unsigned char) in.readByte();
    if (part < wholeSong || part >= numParts || n < 1 || n > kit::NumPieces)
        return false;
    juce::NamedValueSet named;
    for (int i = 0; i < n; ++i)
    {
        const int piece = (int) (unsigned char) in.readByte();
        const auto steps = in.readString();
        if (piece >= kit::NumPieces)
            return false;
        named.set (patternPieceNames[(size_t) piece], steps);
    }
    juce::String error;
    const auto parsed = parsePattern (named, error);
    if (! parsed)
        return false;
    const int keep = part;
    *this = *parsed;
    part = keep;
    return true;
}

std::optional<Pattern> parsePattern (const juce::NamedValueSet& named, juce::String& error)
{
    Pattern p;
    size_t length = 0;
    bool anyHit = false;
    for (auto& entry : named)
    {
        const auto name = entry.name.toString();
        const auto it = std::find_if (patternPieceNames.begin(), patternPieceNames.end(), [&] (auto* n) { return name == n; });
        if (it == patternPieceNames.end())
        {
            error = "Unknown piece: " + name + ". Use " + juce::StringArray (patternPieceNames.data(), (int) patternPieceNames.size()).joinIntoString (", ");
            return std::nullopt;
        }
        if (! entry.value.isString())
        {
            error = name + " must be a string of steps";
            return std::nullopt;
        }
        const auto steps = normalise (entry.value.toString());
        if (steps.empty())
        {
            error = name + ": use only X (accent), x (hit), o (ghost note) and . (rest); spaces and | are ignored";
            return std::nullopt;
        }
        if (length != 0 && steps.size() != length)
        {
            error = "Every piece needs the same number of steps (" + juce::String ((int) length) + "), and " + name + " has " + juce::String ((int) steps.size());
            return std::nullopt;
        }
        length = steps.size();
        anyHit |= steps.find_first_not_of ('.') != std::string::npos;
        p.rows.push_back ({ (uint8_t) std::distance (patternPieceNames.begin(), it), steps });
    }
    if (p.rows.empty() || ! anyHit)
    {
        error = "The pattern has no hits: give at least one piece, e.g. kick, snare and hihat";
        return std::nullopt;
    }
    if (! validLength (length, p.stepsPerBar, p.numBars))
    {
        error = "Each piece needs 16 steps per bar (sixteenths) or 12 (eighth-note triplets), for one or two bars: 12, 16, 24 or 32 steps, not "
              + juce::String ((int) length);
        return std::nullopt;
    }
    return p;
}
} // namespace groove
