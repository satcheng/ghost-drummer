#include "Structure.h"
#include <map>
#include <numeric>

namespace structure
{
namespace
{
float mean (const std::vector<float>& v, int from, int to)
{
    from = juce::jmax (0, from);
    to = juce::jmin ((int) v.size(), to);
    if (to <= from)
        return 0.0f;
    return std::accumulate (v.begin() + from, v.begin() + to, 0.0f) / (float) (to - from);
}
} // namespace

std::vector<std::vector<float>> selfSimilarity (const SongAnalysis& a)
{
    const int n = a.numBars;

    // Bandas: se restan la media de la canción y se escalan por su desviación (z-score)
    std::array<float, 8> bandMean {}, bandStd {};
    for (int k = 0; k < 8; ++k)
    {
        double m = 0.0, s = 0.0;
        for (auto& f : a.barFeatures)
            m += f[(size_t) (12 + k)];
        m /= juce::jmax (1, n);
        for (auto& f : a.barFeatures)
            s += (f[(size_t) (12 + k)] - m) * (f[(size_t) (12 + k)] - m);
        bandMean[(size_t) k] = (float) m;
        bandStd[(size_t) k] = (float) std::sqrt (s / juce::jmax (1, n)) + 1.0e-4f;
    }

    // Vector por compás: croma (12) + timbre (8, con menos peso), normalizado
    std::vector<std::array<float, numBarFeatures>> v ((size_t) n);
    for (int b = 0; b < n; ++b)
    {
        auto& f = a.barFeatures[(size_t) b];
        auto& out = v[(size_t) b];
        for (int k = 0; k < 12; ++k)
            out[(size_t) k] = f[(size_t) k];
        for (int k = 0; k < 8; ++k)
            out[(size_t) (12 + k)] = 0.25f * (f[(size_t) (12 + k)] - bandMean[(size_t) k]) / bandStd[(size_t) k];
        float norm = 0.0f;
        for (auto x : out)
            norm += x * x;
        norm = std::sqrt (norm);
        if (norm > 0.0f)
            for (auto& x : out)
                x /= norm;
    }

    std::vector<std::vector<float>> s ((size_t) n, std::vector<float> ((size_t) n, 0.0f));
    for (int i = 0; i < n; ++i)
        for (int j = i; j < n; ++j)
        {
            float dot = 0.0f;
            for (int k = 0; k < numBarFeatures; ++k)
                dot += v[(size_t) i][(size_t) k] * v[(size_t) j][(size_t) k];
            // Compases en silencio no se parecen a nada salvo a otros silencios
            if (a.isSilentBar (i) != a.isSilentBar (j))
                dot = 0.0f;
            s[(size_t) i][(size_t) j] = s[(size_t) j][(size_t) i] = dot;
        }
    return s;
}

std::vector<float> novelty (const std::vector<std::vector<float>>& s, const std::vector<float>& energy, int L)
{
    const int n = (int) s.size();
    std::vector<float> nov ((size_t) n, 0.0f);
    if (n < 2)
        return nov;

    const float sigma = 0.5f * (float) L;
    for (int b = 1; b < n; ++b)
    {
        float sum = 0.0f, wsum = 0.0f;
        for (int i = -L; i < L; ++i)
            for (int j = -L; j < L; ++j)
            {
                const int x = b + i, y = b + j;
                if (x < 0 || y < 0 || x >= n || y >= n)
                    continue;
                // Tablero: + dentro de cada lado, - entre lados; peso gaussiano
                const float sign = ((i < 0) == (j < 0)) ? 1.0f : -1.0f;
                const float di = (float) i + 0.5f, dj = (float) j + 0.5f;
                const float w = std::exp (-(di * di + dj * dj) / (2.0f * sigma * sigma));
                sum += sign * w * s[(size_t) x][(size_t) y];
                wsum += w;
            }
        nov[(size_t) b] = wsum > 0.0f ? juce::jmax (0.0f, sum / wsum) : 0.0f;
    }

    // Saltos de energía (media de 4 compases antes y después)
    std::vector<float> jump ((size_t) n, 0.0f);
    for (int b = 1; b < n; ++b)
        jump[(size_t) b] = std::abs (mean (energy, b, b + 4) - mean (energy, b - 4, b));

    // Se normaliza con el máximo de la zona interior: la entrada y la cola (a menudo
    // un compás casi en silencio) darían picos enormes que aplastarían el resto
    auto peakOf = [n] (const std::vector<float>& x)
    {
        const int from = n > 8 ? 2 : 0, to = n > 8 ? n - 2 : n;
        return juce::jmax (1.0e-6f, *std::max_element (x.begin() + from, x.begin() + to));
    };
    const float np = peakOf (nov), jp = peakOf (jump);
    for (int b = 0; b < n; ++b)
        nov[(size_t) b] = 0.7f * nov[(size_t) b] / np + 0.3f * jump[(size_t) b] / jp;
    return nov;
}

std::vector<int> pickBoundaries (const std::vector<float>& nov, int n, int minLen, int maxLen)
{
    // Puntuación: novedad + preferencia por múltiplos de 4 y 8 compases
    std::vector<std::pair<float, int>> candidates;
    for (int b = minLen; b <= n - minLen; ++b)
    {
        const bool isPeak = nov[(size_t) b] >= nov[(size_t) b - 1] && (b + 1 >= n || nov[(size_t) b] >= nov[(size_t) b + 1]);
        float score = nov[(size_t) b] + (b % 4 == 0 ? 0.12f : 0.0f) + (b % 8 == 0 ? 0.05f : 0.0f);
        if (isPeak || b % 4 == 0)
            candidates.push_back ({ score, b });
    }
    std::sort (candidates.begin(), candidates.end(), std::greater<>());

    std::vector<int> bounds { 0, n };
    for (auto& [score, b] : candidates)
    {
        if (score < 0.45f)
            break;
        if (std::all_of (bounds.begin(), bounds.end(), [&] (int x) { return std::abs (x - b) >= minLen; }))
            bounds.push_back (b);
    }
    std::sort (bounds.begin(), bounds.end());

    // Secciones demasiado largas se parten por la mitad (en múltiplo de 4 si se puede)
    for (size_t i = 0; i + 1 < bounds.size(); ++i)
    {
        const int len = bounds[i + 1] - bounds[i];
        if (len > maxLen)
        {
            int mid = bounds[i] + len / 2;
            if (len >= 8)
                mid = bounds[i] + ((len / 2 + 2) / 4) * 4;
            bounds.insert (bounds.begin() + (long) i + 1, mid);
            --i; // revisar de nuevo la primera mitad
        }
    }
    return bounds;
}

void detectSections (SongAnalysis& a)
{
    a.sections.clear();
    const int n = a.numBars;
    if (n <= 0)
        return;

    auto ssm = selfSimilarity (a);
    auto nov = novelty (ssm, a.barEnergy, 4);
    auto bounds = n >= 8 ? pickBoundaries (nov, n, 4, 16) : std::vector<int> { 0, n };

    // Matriz normalizada (z-score fuera de la diagonal) para comparar secciones entre sí
    double m = 0.0, sq = 0.0;
    int count = 0;
    for (int i = 0; i < n; ++i)
        for (int j = i + 1; j < n; ++j)
        {
            m += ssm[(size_t) i][(size_t) j];
            sq += ssm[(size_t) i][(size_t) j] * ssm[(size_t) i][(size_t) j];
            ++count;
        }
    m /= juce::jmax (1, count);
    const double sd = std::sqrt (juce::jmax (1.0e-9, sq / juce::jmax (1, count) - m * m));

    // Parecido de dos secciones: media de la diagonal alineada compás a compás
    auto similarity = [&] (const Section& x, const Section& y)
    {
        const int len = juce::jmin (x.numBars, y.numBars);
        double sum = 0.0;
        for (int k = 0; k < len; ++k)
            sum += (ssm[(size_t) (x.firstBar + k)][(size_t) (y.firstBar + k)] - m) / sd;
        // Misma parte de la canción casi siempre tiene una energía parecida
        const double energyGap = juce::jmax (0.0, std::abs ((double) x.energy - (double) y.energy) - 0.15);
        return sum / juce::jmax (1, len) - 4.0 * energyGap;
    };

    std::vector<Section> secs;
    for (size_t i = 0; i + 1 < bounds.size(); ++i)
    {
        Section s;
        s.firstBar = bounds[i];
        s.numBars = bounds[i + 1] - bounds[i];
        s.energy = mean (a.barEnergy, s.firstBar, s.firstBar + s.numBars);
        s.label = -1;
        secs.push_back (s);
    }

    // Etiquetas: cada sección toma la de la más parecida anterior si se parece bastante
    int nextLabel = 0;
    for (size_t i = 0; i < secs.size(); ++i)
    {
        double best = 0.6; // medio sigma largo por encima del parecido medio
        int label = -1;
        for (size_t j = 0; j < i; ++j)
        {
            const double sim = similarity (secs[i], secs[j]);
            if (sim > best)
            {
                best = sim;
                label = secs[j].label;
            }
        }
        secs[i].label = label >= 0 ? label : nextLabel++;
    }

    // Papel de cada etiqueta por energía y número de apariciones
    std::map<int, int> occurrences;
    std::map<int, float> labelEnergy;
    for (auto& s : secs)
    {
        occurrences[s.label]++;
        labelEnergy[s.label] += s.energy * (float) s.numBars;
    }
    std::map<int, int> labelBars;
    for (auto& s : secs)
        labelBars[s.label] += s.numBars;
    for (auto& [l, e] : labelEnergy)
        e /= (float) labelBars[l];

    const float songEnergy = mean (a.barEnergy, 0, n);
    int chorus = -1, verse = -1;
    for (auto& [l, occ] : occurrences)
        if (occ >= 2 && (chorus < 0 || labelEnergy[l] > labelEnergy[chorus]))
            chorus = l;
    for (auto& [l, occ] : occurrences)
        if (l != chorus && occ >= 2 && (verse < 0 || occ > occurrences[verse]))
            verse = l;
    if (chorus >= 0 && verse >= 0 && labelEnergy[verse] > labelEnergy[chorus])
        std::swap (chorus, verse);

    for (size_t i = 0; i < secs.size(); ++i)
    {
        auto& s = secs[i];
        const bool single = occurrences[s.label] == 1;
        if (s.label == chorus)
            s.role = SectionRole::Chorus;
        else if (s.label == verse)
            s.role = SectionRole::Verse;
        else if (i == 0 && single && (s.energy < songEnergy || s.numBars <= 4) && secs.size() > 1)
            s.role = SectionRole::Intro;
        else if (i + 1 == secs.size() && single && s.energy < songEnergy && secs.size() > 1)
            s.role = SectionRole::Outro;
        else if (single)
            s.role = SectionRole::Bridge;
        else
            s.role = SectionRole::Other;
    }

    // Letras en orden de aparición, sin contar intro ni final
    std::map<int, int> letters;
    for (auto& s : secs)
        if (s.role != SectionRole::Intro && s.role != SectionRole::Outro && ! letters.count (s.label))
        {
            const int next = (int) letters.size();
            letters[s.label] = next;
        }
    for (auto& s : secs)
        s.label = letters.count (s.label) ? letters[s.label] : 25;

    // Ajustes iniciales: crash al entrar si no es la primera y no baja mucho la energía;
    // fill al final salvo en la última
    for (size_t i = 0; i < secs.size(); ++i)
    {
        auto& s = secs[i];
        s.crash = i > 0 && (i == 0 || s.energy >= secs[i - 1].energy - 0.15f) && s.role != SectionRole::Outro;
        s.fill = i + 1 < secs.size();
    }
    a.sections = std::move (secs);
}
} // namespace structure
