#pragma once
#include "GrooveLibrary.h"
#include <optional>

// Patrón que escribe el agente («tócame algo tipo drum and bass»): una fila por pieza y un carácter
// por paso. Sustituye al groove del estilo en toda la canción o en las secciones de un tipo; los
// fills, crashes, intensidad, feel, humanize y cambios por tramos siguen funcionando encima.
namespace groove
{
struct Pattern
{
    static constexpr int wholeSong = -1;
    int part = wholeSong;  // toda la canción o un SectionRole
    int stepsPerBar = 16;  // 16 semicorcheas o 12 (tresillos de corchea)
    int numBars = 1;       // 1 o 2
    // Pieza (kit::Piece) y sus pasos: 'X' acento, 'x' golpe, 'o' nota fantasma, '.' silencio
    std::vector<std::pair<uint8_t, std::string>> rows;

    std::vector<Hit> bar (int index) const; // golpes del compás index (en bucle), en la rejilla exacta

    void write (juce::OutputStream&) const;
    bool read (juce::InputStream&, int numParts); // valida como lo que escribe el agente
};

// Nombre de cada pieza para el agente, en el orden de kit::Piece
inline constexpr std::array<const char*, kit::NumPieces> patternPieceNames {
    "kick", "snare", "rim", "hihat", "pedal_hihat", "open_hihat",
    "tom_high", "tom_mid", "tom_floor", "crash", "ride", "ride_bell" };

// Lee las filas que manda el agente ({"kick": "x...x...", ...}); devuelve el patrón o el error
std::optional<Pattern> parsePattern (const juce::NamedValueSet& rows, juce::String& error);
} // namespace groove
