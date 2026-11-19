#pragma once
#include "analysis/SongAnalysis.h"
#include "core/Performance.h"
#include "groove/GrooveLibrary.h"

// Genera la interpretación completa a partir del análisis:
// - Un groove real del dataset por tipo de sección (las repeticiones suenan igual),
//   elegido por estilo, intensidad (energía de la sección) y complejidad.
// - Bombo añadido en los acentos graves de la toma.
// - Crash al entrar en sección y fill en el último compás, según cada sección.
// - Humanize (microtiming original del batería, escalado) y feel (delante/detrás).
// Determinista: misma entrada y misma semilla, misma interpretación.
namespace generator
{
struct Params
{
    groove::Style style = groove::Rock;
    float intensity = 0.5f;   // 0..1, desplaza la energía de todas las secciones
    float complexity = 0.5f;  // 0..1, densidad del groove
    float feelMs = 0.0f;      // negativo: por delante; positivo: por detrás
    float humanize = 0.5f;    // 0 cuantizado, 0.5 natural, 1 exagerado
    float followAccents = 0.6f; // 0..1, cuánto sigue el bombo los acentos de la toma
    int firstBar = 0;         // compás de Ableton donde empieza la toma (0 = compás 1)
    uint32_t seed = 1;
};

Performance generate (const SongAnalysis& analysis, const groove::Library& library, const Params& params);

// Nivel de intensidad (0..1) de una sección con los parámetros dados
float sectionLevel (const Section& section, const Params& params);
} // namespace generator
