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

// Piezas internas, expuestas para los tests
std::vector<std::vector<float>> selfSimilarity (const SongAnalysis& analysis);
std::vector<float> novelty (const std::vector<std::vector<float>>& ssm, const std::vector<float>& barEnergy, int halfKernel);
std::vector<int> segment (const std::vector<float>& novelty, const std::vector<float>& barEnergy);
std::vector<std::pair<int, int>> findBreaks (const std::vector<float>& barEnergy); // [inicio, fin) de cada parón
} // namespace structure
