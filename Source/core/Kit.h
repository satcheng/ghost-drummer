#pragma once
#include <array>
#include <cstdint>

// Piezas del kit y su nota General MIDI. La salida MIDI usa estas notas,
// así que el clip exportado suena igual en un Drum Rack de Ableton.
namespace kit
{
enum Piece : uint8_t
{
    Kick, Snare, SideStick, HatClosed, HatPedal, HatOpen,
    TomHigh, TomMid, TomFloor, Crash, Ride, RideBell,
    NumPieces
};

struct PieceInfo
{
    const char* id;      // nombre de fichero de sus samples
    const char* name;    // nombre visible
    int note;            // nota GM
    float maxSeconds;    // duración máxima del sample
};

inline constexpr std::array<PieceInfo, NumPieces> pieces { {
    { "kick",      "Kick",           36, 2.0f },
    { "snare",     "Snare",          38, 2.0f },
    { "sidestick", "Side stick",     37, 1.0f },
    { "hhclosed",  "Closed hi-hat",  42, 1.0f },
    { "hhpedal",   "Pedal hi-hat",   44, 1.0f },
    { "hhopen",    "Open hi-hat",    46, 3.0f },
    { "tomhigh",   "High tom",       48, 2.5f },
    { "tommid",    "Mid tom",        45, 2.5f },
    { "tomfloor",  "Floor tom",      43, 3.0f },
    { "crash",     "Crash",          49, 5.0f },
    { "ride",      "Ride",           51, 4.0f },
    { "ridebell",  "Ride bell",      53, 4.0f },
} };

// Cada pieza trae de 1 a maxLayers capas de velocity y de 1 a maxRoundRobins golpes por capa
// (cada capa puede tener un número distinto de golpes)
inline constexpr int maxLayers = 8;
inline constexpr int maxRoundRobins = 8;

// Pieza que corresponde a una nota GM entrante (-1 si no hay)
inline int pieceForNote (int note)
{
    switch (note)
    {
        case 35: case 36:                   return Kick;
        case 38: case 40:                   return Snare;
        case 37:                            return SideStick;
        case 42:                            return HatClosed;
        case 44:                            return HatPedal;
        case 46:                            return HatOpen;
        case 48: case 50:                   return TomHigh;
        case 45: case 47:                   return TomMid;
        case 41: case 43:                   return TomFloor;
        case 49: case 52: case 55: case 57: return Crash;
        case 51: case 59:                   return Ride;
        case 53:                            return RideBell;
        default:                            return -1;
    }
}

// Mapa del Groove MIDI Dataset (Roland TD-11) a piezas del kit
inline int pieceForGmdNote (int note)
{
    switch (note)
    {
        case 22: return HatClosed;   // borde del hi-hat cerrado
        case 26: return HatOpen;     // borde del hi-hat abierto
        case 58: return TomFloor;    // aro del tom base
        default: return pieceForNote (note);
    }
}

inline bool isHat (int piece)    { return piece == HatClosed || piece == HatPedal || piece == HatOpen; }
inline bool isTimeKeeper (int p) { return isHat (p) || p == Ride || p == RideBell; }
inline bool isTom (int piece)    { return piece == TomHigh || piece == TomMid || piece == TomFloor; }
} // namespace kit
