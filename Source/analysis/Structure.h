#pragma once
#include "SongAnalysis.h"

// Estructura de la canción a partir de los rasgos por compás:
// 1. Matriz de autosimilitud (compás contra compás).
// 2. Novedad de Foote (kernel en tablero de ajedrez) + saltos de energía
//    -> fronteras de sección, preferiblemente cada 4 u 8 compases.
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
std::vector<int> pickBoundaries (const std::vector<float>& novelty, int numBars, int minLength, int maxLength);
} // namespace structure
