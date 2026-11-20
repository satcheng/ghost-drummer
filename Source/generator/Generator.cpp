#include "Generator.h"
#include "core/Kit.h"
#include <map>
#include <numeric>

namespace generator
{
namespace
{
using groove::ticksPerBeat;
constexpr int stepTicks = ticksPerBeat / stepsPerBeat; // 120

struct Candidate
{
    const groove::Groove* groove;
    float loudRank;  // 0..1 dentro del estilo
    float densRank;  // 0..1 dentro del estilo
};

std::vector<Candidate> rankedPool (const groove::Library& lib, groove::Style style, bool fills)
{
    std::vector<Candidate> pool;
    for (auto& g : lib.grooves)
        if (g.style == style && g.isFill == fills && ! g.bars.empty())
            pool.push_back ({ &g, 0.0f, 0.0f });

    auto rank = [&] (auto key, auto setter)
    {
        std::vector<size_t> idx (pool.size());
        std::iota (idx.begin(), idx.end(), 0);
        std::sort (idx.begin(), idx.end(), [&] (size_t a, size_t b) { return key (pool[a]) < key (pool[b]); });
        for (size_t r = 0; r < idx.size(); ++r)
            setter (pool[idx[r]], pool.size() > 1 ? (float) r / (float) (pool.size() - 1) : 0.5f);
    };
    rank ([] (const Candidate& c) { return c.groove->loudness; }, [] (Candidate& c, float r) { c.loudRank = r; });
    rank ([] (const Candidate& c) { return c.groove->density; },  [] (Candidate& c, float r) { c.densRank = r; });
    return pool;
}

const groove::Groove* chooseBeat (const std::vector<Candidate>& pool, float level, float complexity, double bpm,
                                  bool wantsBackbeat, juce::Random& rng)
{
    const groove::Groove* best = nullptr;
    float bestScore = 1.0e9f;
    for (auto& c : pool)
    {
        const float tempo = std::abs (std::log2 ((float) c.groove->bpm / (float) bpm));
        // Densidad buscada: la complejidad, pero las secciones flojas tocan con menos notas
        const float density = 0.5f * complexity + 0.5f * level;
        const float score = std::abs (c.loudRank - level) + 0.7f * std::abs (c.densRank - density)
                          + 0.35f * tempo + 0.12f * rng.nextFloat()
                          // Un groove de base marca el tiempo con platos y deja los toms para los fills
                          + (c.groove->timeKeepersPerBar < 4.0f ? 0.6f : 0.0f)
                          + 0.5f * juce::jmin (1.0f, c.groove->tomsPerBar / 4.0f)
                          // En rock, pop, hip-hop y shuffle la caja va en 2 y 4
                          + (wantsBackbeat ? 0.9f * (1.0f - c.groove->backbeat) : 0.0f);
        if (score < bestScore)
        {
            bestScore = score;
            best = c.groove;
        }
    }
    return best;
}

// Fill como lo tocaría un batería: arranca en la caja, baja por los toms (agudo, medio, base)
// y crece en volumen hasta el siguiente compás. Las figuras salen de un vocabulario corto y
// conocido; la semilla elige entre ellas.
//   beats: tiempos que dura (los últimos del compás); subdivision: 2 corcheas, 3 tresillos, 4 semicorcheas
std::vector<groove::Hit> makeFill (int beats, int subdivision, float level, bool kickOnBeats, juce::Random& rng)
{
    using P = kit::Piece;
    const int perBeat = subdivision;
    const int notes = beats * perBeat;

    // Figura: una pieza por nota ('.' silencio). Se elige una de cada familia según la longitud.
    static const std::vector<std::string> oneBeat4 { "SSSS", "SSHM", "S.HF", "SSMF" };
    static const std::vector<std::string> twoBeats4 { "SSSSHHFF", "SSHHMMFF", "S.SSH.F.", "SSSSHMFF" };
    static const std::vector<std::string> fourBeats4 { "S.S.S.S.SSHHMMFF", "S.S.SSSSHHHHFFFF", "SSSSS.SSHHMM.FFF" };
    static const std::vector<std::string> oneBeat3 { "SSS", "SHF" };
    static const std::vector<std::string> twoBeats3 { "SSSHHF", "SSHMMF" };
    static const std::vector<std::string> oneBeat2 { "SS", "HF" };
    static const std::vector<std::string> twoBeats2 { "SSHF", "SHMF" };

    const std::vector<std::string>* pool = nullptr;
    if (perBeat == 3)      pool = beats == 1 ? &oneBeat3 : &twoBeats3;
    else if (perBeat == 2) pool = beats == 1 ? &oneBeat2 : &twoBeats2;
    else                   pool = beats == 1 ? &oneBeat4 : beats == 2 ? &twoBeats4 : &fourBeats4;
    std::string figure = (*pool)[(size_t) rng.nextInt ((int) pool->size())];
    while ((int) figure.size() < notes)      // 4 tiempos con tresillos/corcheas: se dobla la de 2
        figure = std::string (figure.size(), 'S').substr (0, (size_t) notes - figure.size()) + figure;

    std::vector<groove::Hit> hits;
    const int from = (4 - beats) * ticksPerBeat;
    for (int n = 0; n < notes; ++n)
    {
        const char c = figure[(size_t) n];
        if (c == '.')
            continue;
        const int piece = c == 'S' ? P::Snare : c == 'H' ? P::TomHigh : c == 'M' ? P::TomMid : P::TomFloor;
        const float progress = (float) n / (float) juce::jmax (1, notes - 1);
        const bool onBeat = n % perBeat == 0;
        float v = (0.55f + 0.4f * level) * (0.75f + 0.25f * progress) * (onBeat ? 1.0f : 0.88f);
        const int tick = from + n * ticksPerBeat / perBeat;
        hits.push_back ({ (int16_t) tick, (uint8_t) piece, (uint8_t) juce::jlimit (20, 127, (int) (v * 127.0f)) });
        if (kickOnBeats && onBeat)
            hits.push_back ({ (int16_t) tick, P::Kick, (uint8_t) juce::jlimit (20, 127, (int) (v * 110.0f)) });
    }
    return hits;
}

bool hasPieceNear (const std::vector<groove::Hit>& bar, int tick, int tolerance, std::initializer_list<int> pieces)
{
    return std::any_of (bar.begin(), bar.end(), [&] (auto& h)
    {
        return std::abs (h.offset - tick) <= tolerance
            && std::find (pieces.begin(), pieces.end(), (int) h.piece) != pieces.end();
    });
}
} // namespace

float sectionLevel (const Section& s, const Params& p)
{
    return juce::jlimit (0.0f, 1.0f, 0.125f + 0.75f * s.energy + 0.9f * (p.intensity - 0.5f) + s.intensityOffset);
}

Performance generate (const SongAnalysis& a, const groove::Library& lib, const Params& p)
{
    Performance perf;
    perf.firstBar = p.firstBar;
    perf.numBars = a.numBars;
    perf.beatsPerBar = a.beatsPerBar;
    perf.bpm = a.bpm;
    if (! a.isValid() || a.beatsPerBar != 4)
        return perf;

    auto beats = rankedPool (lib, p.style, false);
    if (beats.empty())
        beats = rankedPool (lib, groove::Rock, false);
    if (beats.empty())
        return perf;

    // Humanize: 0 cuantiza, 0.5 deja el microtiming original, 1 lo exagera y añade algo de azar
    const float timingScale = p.humanize <= 0.5f ? p.humanize * 2.0f : 1.0f + (p.humanize - 0.5f);
    const double beatsPerSecond = a.bpm / 60.0;
    const double jitterBeats = juce::jmax (0.0f, p.humanize - 0.5f) * 2.0 * 0.006 * beatsPerSecond;
    const float velJitter = 0.06f * p.humanize;
    // El batería se pone donde va la toma (no donde va el clic) y el feel se suma encima
    const double feelBeats = (a.timingOffsetMs + p.feelMs) / 1000.0 * beatsPerSecond;
    const bool tripletGrid = p.style == groove::Shuffle;
    const bool backbeatStyle = p.style == groove::Rock || p.style == groove::Pop || p.style == groove::HipHop || p.style == groove::Shuffle;

    // Un groove (y compás de arranque) por tipo de sección, elegido con su nivel medio
    struct Choice { const groove::Groove* groove; int start; };
    std::map<int, Choice> choices;
    std::map<int, std::pair<float, int>> levelByKey;
    auto keyOf = [] (const Section& s) { return s.label * 8 + (int) s.role; };
    for (auto& s : a.sections)
    {
        auto& lv = levelByKey[keyOf (s)];
        lv.first += sectionLevel (s, p);
        lv.second++;
    }
    for (auto& [key, lv] : levelByKey)
    {
        juce::Random rng ((juce::int64) p.seed * 7919 + key);
        const auto* g = chooseBeat (beats, lv.first / (float) lv.second, p.complexity, a.bpm, backbeatStyle, rng);
        choices[key] = { g, rng.nextInt ((int) g->steadyBars.size()) };
    }

    juce::Random jitterRng ((juce::int64) p.seed);
    const int steps = a.stepsPerBar();

    for (size_t si = 0; si < a.sections.size(); ++si)
    {
        const auto& s = a.sections[si];
        const float level = sectionLevel (s, p);
        const bool isLast = si + 1 == a.sections.size();
        const bool nextStartsSilent = ! isLast && a.isSilentBar (a.sections[si + 1].firstBar);

        // Cómo toca un batería según lo floja que sea la sección:
        // - intro muy floja: espera y entra con una anacrusa hacia la sección siguiente
        // - sección floja (o intro tranquila): versión ligera del groove, solo platos y bombo en 1 y 3;
        //   en la intro, anticipa el groove de la sección que viene
        // - resto: el groove completo
        enum class Mode { Tacet, Light, Full };
        const bool intro = s.role == SectionRole::Intro;
        const bool isBreak = s.role == SectionRole::Break;
        const Mode mode = (isBreak || (intro && level < 0.3f)) ? Mode::Tacet
                        : (level < 0.3f || (intro && level < 0.45f)) ? Mode::Light
                        : Mode::Full;
        const auto& ref = ((intro || isBreak) && ! isLast) ? a.sections[si + 1] : s;
        const auto choice = choices[keyOf (ref)];
        const auto& g = *choice.groove;

        PerformedSection info;
        info.firstBar = p.firstBar + s.firstBar;
        info.numBars = s.numBars;
        info.grooveName = mode == Mode::Tacet ? "espera y entra" : mode == Mode::Light ? g.name + " (ligero)" : g.name;

        for (int i = 0; i < s.numBars; ++i)
        {
            const int bar = s.firstBar + i;
            if (a.isSilentBar (bar))
                continue;

            // Compases consecutivos del groove original, saltando la entrada y los fills que el batería metió
            const auto& steady = g.steadyBars;
            auto hits = g.bars[(size_t) steady[(size_t) ((choice.start + i) % (int) steady.size())]];
            if (mode == Mode::Tacet)
            {
                hits.clear();
                // Parón: si la toma corta con un golpe, la batería lo marca con la banda y calla
                if (isBreak && i == 0 && si > 0 && a.stepAccent[(size_t) (bar * steps)] > 0.5f)
                {
                    const auto vel = (uint8_t) juce::jlimit (60, 120, (int) (127.0f * sectionLevel (a.sections[si - 1], p)));
                    hits.push_back ({ 0, kit::Crash, vel });
                    hits.push_back ({ 0, kit::Kick, vel });
                }
            }
            else if (mode == Mode::Light)
            {
                hits.erase (std::remove_if (hits.begin(), hits.end(), [] (auto& h)
                {
                    const bool kickOnOneOrThree = h.piece == kit::Kick
                        && (std::abs (h.offset) < stepTicks / 2 || std::abs (h.offset - 2 * ticksPerBeat) < stepTicks / 2);
                    return ! (kit::isTimeKeeper (h.piece) || kickOnOneOrThree);
                }), hits.end());
                for (auto& h : hits)
                    h.velocity = (uint8_t) juce::jmax (1, h.velocity * 3 / 4);
            }

            std::vector<groove::Hit> fillHits; // con su propio volumen: crece hacia la sección siguiente

            // Fill en el último compás, según la transición:
            // sube la energía -> 2 tiempos (4 si sube mucho y se pide complejidad); baja -> remate de 1 tiempo o nada
            const bool fillBar = s.fill && i == s.numBars - 1 && ! isLast && ! nextStartsSilent;
            if (fillBar)
            {
                const auto& next = a.sections[si + 1];
                const float rise = next.energy - s.energy;
                juce::Random rng ((juce::int64) p.seed * 104729 + (juce::int64) (s.label * 31 + next.label));
                int fillBeats = rise > 0.4f && p.complexity > 0.65f && mode == Mode::Full ? 4
                              : rise > -0.15f ? 2
                              : rise > -0.35f ? 1 : 0;
                if (mode != Mode::Full)
                    fillBeats = juce::jmin (fillBeats, 1); // anacrusa o remate corto
                if (fillBeats > 0)
                {
                    const int subdivision = p.style == groove::Shuffle ? 3 : (a.bpm > 150.0 || p.complexity < 0.25f) ? 2 : 4;
                    // Al bajar de energía el remate es más suave
                    const float fillLevel = rise < -0.15f ? level * 0.7f : juce::jmax (level, sectionLevel (next, p));
                    const int from = (4 - fillBeats) * ticksPerBeat - stepTicks / 4;
                    hits.erase (std::remove_if (hits.begin(), hits.end(), [&] (auto& h) { return h.offset >= from; }), hits.end());
                    fillHits = makeFill (fillBeats, subdivision, fillLevel, p.complexity > 0.5f && rise > 0.0f, rng);
                    info.hasFill = true;
                }
            }

            // Crash al entrar: sustituye al hi-hat/ride del primer tiempo y lleva bombo
            if (i == 0 && s.crash)
            {
                hits.erase (std::remove_if (hits.begin(), hits.end(), [] (auto& h)
                            { return h.offset < stepTicks * 3 / 4 && kit::isTimeKeeper (h.piece); }), hits.end());
                hits.push_back ({ 0, kit::Crash, 112 });
                if (! hasPieceNear (hits, 0, stepTicks / 2, { kit::Kick }))
                    hits.push_back ({ 0, kit::Kick, 105 });
                info.hasCrash = true;
            }

            // Con backbeat, el bombo marca el 1 de cada compás: es lo que ancla al resto de la banda
            if (backbeatStyle && mode == Mode::Full && ! hasPieceNear (hits, 0, stepTicks / 2, { kit::Kick }))
                hits.push_back ({ 0, kit::Kick, 100 });

            // El bombo sigue los acentos de la toma (no en el fill, ni encima de la caja, ni en secciones ligeras)
            if (! fillBar && mode == Mode::Full && p.followAccents > 0.0f)
            {
                float barMean = 0.0f;
                std::vector<float> acc ((size_t) steps);
                for (int k = 0; k < steps; ++k)
                {
                    const auto gs = (size_t) (bar * steps + k);
                    acc[(size_t) k] = a.stepLow[gs]; // el bombo sigue a los graves (bajo, bombo de la toma)
                    barMean += acc[(size_t) k] / (float) steps;
                }
                // Solo los acentos claros, en corcheas (semicorcheas si se pide mucho), sin pegarse a otro golpe
                const float threshold = juce::jmax (0.65f + 0.3f * (1.0f - p.followAccents), 2.5f * barMean);
                int added = 0;
                const int maxAdded = p.followAccents < 0.3f ? 0 : p.followAccents < 0.8f ? 1 : 2;
                const int stride = p.followAccents > 0.8f ? 1 : 2;
                for (int k = 0; k < steps && added < maxAdded; k += stride)
                {
                    const int tick = k * stepTicks;
                    if (acc[(size_t) k] < threshold
                        || hasPieceNear (hits, tick, stepTicks * 3 / 2, { kit::Kick })
                        || hasPieceNear (hits, tick, stepTicks / 2, { kit::Snare, kit::SideStick }))
                        continue;
                    hits.push_back ({ (int16_t) tick, kit::Kick, (uint8_t) (70 + 40 * acc[(size_t) k]) });
                    ++added;
                }
            }

            // Dinámica: compases más fuertes que la media de la sección suenan más
            const float barGain = juce::jlimit (0.5f, 1.2f, 0.6f + 0.6f * level + 0.25f * (a.barEnergy[(size_t) bar] - s.energy));
            const auto groovePart = hits.size();
            hits.insert (hits.end(), fillHits.begin(), fillHits.end());
            for (size_t hi = 0; hi < hits.size(); ++hi)
            {
                const auto& h = hits[hi];
                const float gain = hi < groovePart ? barGain : 1.0f;
                const int g16 = (int) std::lround (h.offset / (double) stepTicks) * stepTicks;
                const int g3 = (int) std::lround (h.offset / (ticksPerBeat / 3.0)) * (ticksPerBeat / 3);
                const int grid = (tripletGrid && std::abs (h.offset - g3) < std::abs (h.offset - g16)) ? g3 : g16;
                const double offset = grid + (double) (h.offset - grid) * (double) timingScale;

                DrumHit d;
                d.piece = h.piece;
                d.beat = (p.firstBar + bar) * 4.0 + offset / ticksPerBeat + feelBeats
                       + jitterBeats * (2.0 * jitterRng.nextDouble() - 1.0);
                d.velocity = juce::jlimit (0.02f, 1.0f, h.velocity / 127.0f * gain
                                                         * (1.0f + velJitter * (2.0f * jitterRng.nextFloat() - 1.0f)));
                perf.hits.push_back (d);
            }
        }
        perf.sections.push_back (info);
    }

    perf.sort();
    return perf;
}
} // namespace generator
