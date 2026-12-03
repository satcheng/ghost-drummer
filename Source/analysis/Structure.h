#pragma once
#include "SongAnalysis.h"

// Estructura de la canción a partir de los rasgos por compás:
// 1. Matriz de autosimilitud (compás contra compás).
// 2. Novedad de Foote (kernel en tablero de ajedrez) + saltos de energía. Los parones
//    (compases casi en silencio entre música) son fronteras fijas; el resto se elige
//    buscando la mejor combinación de novedad y longitudes típicas (8, 16, 4, 12).
// 3. Secciones que se parecen comparten etiqueta (A, B, C...).
// 4. Papel de cada etiqueta (estrofa, estribillo...) por energía y repetición,
//    y ajustes iniciales de fill y crash.
namespace structure
{
// Rellena analysis.sections
void detectSections (SongAnalysis& analysis);

// La estructura que da el músico: dónde empieza cada parte (compás de la toma) y qué es. Las partes
// del mismo tipo comparten letra (y groove); la energía sale del audio y fill y crash, de las reglas
// de siempre. starts va en orden, empieza en 0 y cada uno dentro de la canción.
void setSections (SongAnalysis& analysis, const std::vector<std::pair<int, SectionRole>>& starts);

// Energía media de una sección y ajustes iniciales de fill y crash (los usan las dos de arriba)
float sectionEnergy (const SongAnalysis& analysis, int firstBar, int numBars);
void applyDefaults (std::vector<Section>& sections);

// Piezas internas, expuestas para los tests
std::vector<std::vector<float>> selfSimilarity (const SongAnalysis& analysis);
std::vector<float> novelty (const std::vector<std::vector<float>>& ssm, const std::vector<float>& barEnergy, int halfKernel);
std::vector<int> segment (const std::vector<float>& novelty, const std::vector<float>& barEnergy);
std::vector<std::pair<int, int>> findBreaks (const std::vector<float>& barEnergy); // [inicio, fin) de cada parón
} // namespace structure
