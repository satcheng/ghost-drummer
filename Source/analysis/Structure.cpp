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

std::vector<std::pair<int, int>> findBreaks (const std::vector<float>& energy)
{
    // Rachas de 1 a 4 compases muy flojos con música antes y después
    std::vector<std::pair<int, int>> breaks;
    const int n = (int) energy.size();
    for (int b = 1; b < n; ++b)
    {
        if (energy[(size_t) b] >= 0.2f || energy[(size_t) b - 1] < 0.2f)
            continue;
        int e = b;
        while (e < n && energy[(size_t) e] < 0.2f)
            ++e;
        if (e < n && e - b <= 4)
            breaks.push_back ({ b, e });
        b = e;
    }
    return breaks;
}

namespace
{
// Lo típica que es una sección de L compases
float lengthPrior (int L)
{
    switch (L)
    {
        case 8:  return 0.3f;
        case 16: return 0.25f;
        case 4:  return 0.15f;
        case 12: return 0.15f;
        case 6: case 10: case 14: return -0.05f;
        case 2:  return -0.35f;
        default: return L > 16 ? -0.3f - 0.05f * (float) (L - 16) : -0.3f;
    }
}

// Mejores fronteras dentro de [from, to) por programación dinámica
void segmentSpan (const std::vector<float>& nov, int from, int to, std::vector<int>& bounds)
{
    const int len = to - from;
    if (len < 6)
        return; // demasiado corto para partirlo
    constexpr int maxLen = 24;
    constexpr float boundaryCost = 0.4f;
    std::vector<float> best ((size_t) len + 1, -1.0e9f);
    std::vector<int> prev ((size_t) len + 1, -1);
    best[0] = 0.0f;
    for (int e = 2; e <= len; ++e)
        for (int b = juce::jmax (0, e - maxLen); b <= e - 2; ++b)
        {
            if (best[(size_t) b] < -1.0e8f)
                continue;
            const float gain = b == 0 ? 0.0f : nov[(size_t) (from + b)] - boundaryCost;
            const float score = best[(size_t) b] + gain + lengthPrior (e - b);
            if (score > best[(size_t) e])
            {
                best[(size_t) e] = score;
                prev[(size_t) e] = b;
            }
        }
    for (int e = len; e > 0 && prev[(size_t) e] > 0; e = prev[(size_t) e])
        bounds.push_back (from + prev[(size_t) e]);
}
} // namespace

std::vector<int> segment (const std::vector<float>& nov, const std::vector<float>& energy)
{
    const int n = (int) nov.size();
    std::vector<int> bounds { 0, n };
    for (auto [b, e] : findBreaks (energy))
    {
        bounds.push_back (b);
        bounds.push_back (e);
    }
    std::sort (bounds.begin(), bounds.end());
    bounds.erase (std::unique (bounds.begin(), bounds.end()), bounds.end());

    // La cola final floja (el último acorde sonando) va con la última sección
    int tail = n;
    while (tail > 1 && energy[(size_t) tail - 1] < 0.2f)
        --tail;

    const auto fixed = bounds;
    for (size_t i = 0; i + 1 < fixed.size(); ++i)
        segmentSpan (nov, fixed[i], i + 2 == fixed.size() ? juce::jmax (fixed[i] + 1, tail) : fixed[i + 1], bounds);
    std::sort (bounds.begin(), bounds.end());
    return bounds;
}

void detectSections (SongAnalysis& a)
{
    a.sections.clear();
    a.structureFromMusician = false;
    const int n = a.numBars;
    if (n <= 0)
        return;

    auto ssm = selfSimilarity (a);
    auto nov = novelty (ssm, a.barEnergy, 4);
    auto bounds = n >= 8 ? segment (nov, a.barEnergy) : std::vector<int> { 0, n };
    const auto breaks = findBreaks (a.barEnergy);
    auto isBreak = [&] (int firstBar) { return std::any_of (breaks.begin(), breaks.end(), [&] (auto& br) { return br.first == firstBar; }); };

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
        if (isBreak (secs[i].firstBar))
        {
            secs[i].role = SectionRole::Break;
            secs[i].label = 1000; // aparte
            continue;
        }
        double best = 0.6; // medio sigma largo por encima del parecido medio
        int label = -1;
        for (size_t j = 0; j < i; ++j)
        {
            if (secs[j].role == SectionRole::Break)
                continue;
            const double sim = similarity (secs[i], secs[j]);
            if (sim > best)
            {
                best = sim;
                label = secs[j].label;
            }
        }
        secs[i].label = label >= 0 ? label : nextLabel++;
    }

    // Una parte que se repite seguida es una sola sección (hasta 16 compases)
    for (size_t i = 1; i < secs.size();)
    {
        auto& prevSec = secs[i - 1];
        const auto& cur = secs[i];
        if (cur.role != SectionRole::Break && prevSec.role != SectionRole::Break && cur.label == prevSec.label
            && prevSec.numBars + cur.numBars <= 16)
        {
            prevSec.energy = (prevSec.energy * (float) prevSec.numBars + cur.energy * (float) cur.numBars) / (float) (prevSec.numBars + cur.numBars);
            prevSec.numBars += cur.numBars;
            secs.erase (secs.begin() + (long) i);
        }
        else
            ++i;
    }

    // Papel de cada etiqueta por energía y número de apariciones
    std::map<int, int> occurrences;
    std::map<int, float> labelEnergy;
    for (auto& s : secs)
    {
        if (s.role == SectionRole::Break)
            continue;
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
        if (s.role == SectionRole::Break)
            continue;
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
        if (SongAnalysis::hasLetter (s.role) && ! letters.count (s.label))
        {
            const int next = (int) letters.size();
            letters[s.label] = next;
        }
    for (auto& s : secs)
        s.label = letters.count (s.label) ? letters[s.label] : 25;

    applyDefaults (secs);
    a.sections = std::move (secs);
}

float sectionEnergy (const SongAnalysis& a, int firstBar, int numBars)
{
    return mean (a.barEnergy, firstBar, firstBar + numBars);
}

// Ajustes iniciales: crash al entrar si no es la primera y no baja mucho la energía (o si entra el
// estribillo); fill al final salvo en la última y antes de un parón
void applyDefaults (std::vector<Section>& secs)
{
    for (size_t i = 0; i < secs.size(); ++i)
    {
        auto& s = secs[i];
        const bool nextIsBreak = i + 1 < secs.size() && secs[i + 1].role == SectionRole::Break;
        s.crash = i > 0 && (s.energy >= secs[i - 1].energy - 0.15f || s.role == SectionRole::Chorus)
               && s.role != SectionRole::Outro && s.role != SectionRole::Break;
        if (i > 0 && secs[i - 1].role == SectionRole::Break && s.role != SectionRole::Outro)
            s.crash = true; // se vuelve del parón con crash
        s.fill = i + 1 < secs.size() && ! nextIsBreak;
        s.intensityOffset = 0.0f;
    }
}

namespace
{
// Letras cuando el músico ha dicho qué es cada parte: estrofa, preestribillo, estribillo y puente
// llevan una letra por tipo; el resto (partes, solos) conserva su parecido. En orden de aparición.
void relabel (std::vector<Section>& secs)
{
    std::map<int, int> letters;
    for (auto& s : secs)
    {
        if (! SongAnalysis::hasLetter (s.role))
        {
            s.label = 25;
            continue;
        }
        const bool byRole = s.role == SectionRole::Verse || s.role == SectionRole::PreChorus || s.role == SectionRole::Chorus
                         || s.role == SectionRole::Bridge;
        const int key = byRole ? 1000 + (int) s.role : s.label;
        if (! letters.count (key))
        {
            const int next = juce::jmin (24, (int) letters.size());
            letters[key] = next;
        }
        s.label = letters[key];
    }
}
} // namespace

void setSections (SongAnalysis& a, const std::vector<std::pair<int, SectionRole>>& starts)
{
    std::vector<Section> secs;
    for (size_t i = 0; i < starts.size(); ++i)
    {
        Section s;
        s.firstBar = starts[i].first;
        s.numBars = (i + 1 < starts.size() ? starts[i + 1].first : a.numBars) - s.firstBar;
        s.role = starts[i].second;
        s.energy = sectionEnergy (a, s.firstBar, s.numBars);
        s.label = (int) i; // los solos distintos no se parecen entre sí
        secs.push_back (s);
    }
    relabel (secs);
    applyDefaults (secs);
    a.sections = std::move (secs);
    a.structureFromMusician = true;
}

void setPart (SongAnalysis& a, int fromBar, int toBar, SectionRole role)
{
    const int n = a.numBars;
    if (a.sections.empty() || fromBar < 0 || fromBar >= n)
        return;
    if (toBar < 0)
        for (auto& s : a.sections)
            if (fromBar >= s.firstBar && fromBar < s.firstBar + s.numBars)
                toBar = s.firstBar + s.numBars;
    toBar = juce::jlimit (fromBar + 1, n, toBar);

    // Fronteras de siempre, más las de la parte nueva; dentro de ella no queda ninguna
    std::vector<int> bounds { fromBar, toBar };
    for (auto& s : a.sections)
        if (s.firstBar < fromBar || s.firstBar >= toBar)
            bounds.push_back (s.firstBar);
    std::sort (bounds.begin(), bounds.end());
    bounds.erase (std::unique (bounds.begin(), bounds.end()), bounds.end());
    bounds.erase (std::remove_if (bounds.begin(), bounds.end(), [n] (int b) { return b >= n; }), bounds.end()); // el final no abre sección

    const auto old = a.sections;
    auto sectionAt = [&] (int bar) -> const Section&
    {
        for (auto& s : old)
            if (bar >= s.firstBar && bar < s.firstBar + s.numBars)
                return s;
        return old.back();
    };
    std::vector<Section> secs;
    std::vector<bool> untouched;
    for (size_t i = 0; i < bounds.size(); ++i)
    {
        const int first = bounds[i], last = i + 1 < bounds.size() ? bounds[i + 1] : n;
        const auto& was = sectionAt (first);
        Section s = was;
        s.firstBar = first;
        s.numBars = last - first;
        if (first == fromBar)
            s.role = role;
        s.energy = sectionEnergy (a, s.firstBar, s.numBars);
        untouched.push_back (first != fromBar && was.firstBar == first && was.numBars == s.numBars);
        secs.push_back (s);
    }
    relabel (secs);

    // Ajustes iniciales solo para las secciones nuevas o cortadas; las demás conservan los suyos
    auto defaults = secs;
    applyDefaults (defaults);
    for (size_t i = 0; i < secs.size(); ++i)
        if (! untouched[i])
        {
            secs[i].fill = defaults[i].fill;
            secs[i].crash = defaults[i].crash;
            secs[i].intensityOffset = 0.0f;
        }
    a.sections = std::move (secs);
    a.structureFromMusician = true;
}
} // namespace structure
