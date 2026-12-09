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

// Figuras de fill que conoce el batería: una pieza por nota ('.' silencio), por duración y
// subdivisión (bajar por los toms, redobles de caja, caja y toms alternados, figuras con silencios)
const std::vector<std::string>& fillPool (int beats, int perBeat)
{
    static const std::vector<std::string> oneBeat4 { "SSSS", "SSHM", "S.HF", "SSMF", "S.SS", "SSFF", ".SSS", "S.FF", "HHFF" };
    static const std::vector<std::string> twoBeats4 { "SSSSHHFF", "SSHHMMFF", "S.SSH.F.", "SSSSHMFF", "S.S.SSSS", "SFSFSFSF",
                                                      "..SSHHFF", "S..SS.SS", "SSHHSSFF", "S.HHM.FF", "SSS.FFF." };
    static const std::vector<std::string> fourBeats4 { "S.S.S.S.SSHHMMFF", "S.S.SSSSHHHHFFFF", "SSSSS.SSHHMM.FFF", "S.SSS.SSS.SSSSSS",
                                                       "SSHHSSMMSSFFSSFF", "S..S..S.SSHHMMFF" };
    static const std::vector<std::string> oneBeat3 { "SSS", "SHF", "S.S", "SSF" };
    static const std::vector<std::string> twoBeats3 { "SSSHHF", "SSHMMF", "S.SSSS", "SHFSHF" };
    static const std::vector<std::string> oneBeat2 { "SS", "HF", "SF" };
    static const std::vector<std::string> twoBeats2 { "SSHF", "SHMF", "SSSS", "S.SF" };
    if (perBeat == 3) return beats == 1 ? oneBeat3 : twoBeats3;
    if (perBeat == 2) return beats == 1 ? oneBeat2 : twoBeats2;
    return beats == 1 ? oneBeat4 : beats == 2 ? twoBeats4 : fourBeats4;
}

// Lo que un batería usa en un tema: pocos recursos, que repite con intención en vez de estrenar
// uno en cada cambio. Lo elige la semilla al empezar:
// - Fills: dos figuras de diario (cada transición usa siempre la misma) y una reservada para entrar
//   al estribillo. Al repetirse cambian un detalle, nunca el primer golpe ni el remate.
// - Un adorno de toms para la sección más fuerte, en algunos finales de frase y no más.
// - Cuánto abre el charles al cerrar cada frase.
class Repertoire
{
public:
    enum FillSlot { Everyday = 0, IntoChorus = 2 };
    static constexpr int tomBudget = 3; // veces que saca el adorno de toms en todo el tema

    explicit Repertoire (uint32_t songSeed) : seed (songSeed)
    {
        juce::Random r ((juce::int64) seed * 53 + 11);
        tomFigure = r.nextInt (3);
        phraseOpen = 0.5f + 0.15f * r.nextFloat();
    }

    // Figura para un fill. slot: 0 o 1 (de diario) o IntoChorus
    std::string fill (int beats, int perBeat, int slot)
    {
        const auto& pool = fillPool (beats, perBeat);
        // El orden de las figuras es propio de cada tema: usa las primeras
        juce::Random order ((juce::int64) seed * 977 + beats * 10 + perBeat);
        std::vector<size_t> idx (pool.size());
        std::iota (idx.begin(), idx.end(), 0);
        for (size_t i = idx.size() - 1; i > 0; --i)
            std::swap (idx[i], idx[(size_t) order.nextInt ((int) i + 1)]);
        std::string figure = pool[idx[(size_t) slot % idx.size()]];

        const int use = uses[{ &pool, slot }]++;
        if (use > 0 && figure.size() > 2)
        {
            // Cada repetición toca un sitio distinto de la figura
            juce::Random r ((juce::int64) seed * 31337 + slot * 101 + (juce::int64) figure.size());
            const int inner = (int) figure.size() - 2;
            char& c = figure[(size_t) (1 + (r.nextInt (inner) + use) % inner)];
            c = c == '.' ? 'S' : c == 'S' ? (use % 2 == 1 ? '.' : 'H') : c == 'H' ? 'M' : c == 'M' ? 'F' : 'M';
        }
        return figure;
    }

    bool takeTomResource()
    {
        if (tomUses >= tomBudget)
            return false;
        ++tomUses;
        return true;
    }

    int tomFigure = 0;      // 0: tom base en el «3 e»; 1: tom alto y base en «4 y a»; 2: base en «4 y a»
    float phraseOpen = 0.6f; // apertura del charles en el «y» del 4 al cerrar frase

private:
    uint32_t seed;
    std::map<std::pair<const void*, int>, int> uses;
    int tomUses = 0;
};

// Fill como lo tocaría un batería: crece en volumen hasta el siguiente compás.
//   beats: tiempos que dura (los últimos del compás); subdivision: 2 corcheas, 3 tresillos, 4 semicorcheas
std::vector<groove::Hit> makeFill (int beats, int subdivision, float level, bool kickOnBeats, std::string figure)
{
    using P = kit::Piece;
    const int perBeat = subdivision;
    const int notes = beats * perBeat;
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

// El 4/4 de manual, siempre con charles: corcheas (semicorcheas en las partes fuertes con mucha
// complejidad), caja en 2 y 4. El bombo forma una frase de 2 compases: el primero va en 1 y 3
// («3 y» en las partes fuertes); con complejidad alta, el segundo responde con «2 y» y entran
// notas fantasma de caja justo antes de cada golpe. Por defecto, el patrón llano.
// Las notas van exactas en la rejilla, con la acentuación de manual (el charles marca la negra,
// el 1 algo más); el timing y la respiración los pone después un batería real (applyFeel).
std::vector<groove::Hit> basicBar (float level, float complexity, bool triplet, bool answer)
{
    const int off8 = triplet ? ticksPerBeat * 2 / 3 : ticksPerBeat / 2; // shuffle: corchea de tresillo
    const bool loud = level >= 0.7f;
    const bool sixteenths = loud && complexity >= 0.8f && ! triplet;
    const float lift = loud ? 6.0f : 0.0f; // partes fuertes: el charles suena más abierto de fuerza
    std::vector<groove::Hit> h;
    auto add = [&] (int tick, int piece, float vel)
    {
        h.push_back ({ (int16_t) tick, (uint8_t) piece, (uint8_t) juce::jlimit (1, 127, juce::roundToInt (vel)) });
    };
    for (int b = 0; b < 4; ++b)
    {
        const int t = b * ticksPerBeat;
        add (t, kit::HatClosed, 98.0f + lift + (b == 0 ? 8.0f : 0.0f));
        add (t + off8, kit::HatClosed, 60.0f + lift);
        if (sixteenths)
        {
            add (t + stepTicks, kit::HatClosed, 44.0f + lift);
            add (t + 3 * stepTicks, kit::HatClosed, 46.0f + lift);
        }
    }

    // Bombo: frase de 2 compases
    add (0, kit::Kick, 112);
    add (2 * ticksPerBeat, kit::Kick, 104);
    if (! answer)
    {
        if (level >= 0.6f && complexity >= 0.35f)
            add (2 * ticksPerBeat + off8, kit::Kick, 92);
    }
    else
    {
        if (level >= 0.6f && complexity >= 0.35f && complexity < 0.6f) // sin respuesta: igual que el primero
            add (2 * ticksPerBeat + off8, kit::Kick, 92);
        if (complexity >= 0.6f)
            add (ticksPerBeat + off8, kit::Kick, 94);                          // «2 y»
        if (complexity >= 0.75f && ! triplet)
            add (ticksPerBeat + 3 * stepTicks, kit::Kick, 86);             // «2 a»: doble antes del 3
    }

    add (ticksPerBeat, kit::Snare, 110);
    add (3 * ticksPerBeat, kit::Snare, 114);
    if (complexity >= 0.65f && ! triplet) // fantasmas: «1 a» y «3 a», casi sin volumen
    {
        add (3 * stepTicks, kit::Snare, 30);
        add (2 * ticksPerBeat + 3 * stepTicks, kit::Snare, 34);
    }
    return h;
}

// Familias de piezas para copiar el feel: platos que marcan el tiempo, caja y bombo
int feelFamily (int piece)
{
    if (kit::isTimeKeeper (piece)) return 0;
    if (piece == kit::Snare || piece == kit::SideStick) return 1;
    if (piece == kit::Kick) return 2;
    return -1;
}

// Fuerza media del batería por familia y semicorchea, en todo el groove: la referencia para saber
// si un golpe concreto lo tocó más fuerte o más flojo de lo que suele en esa posición
using FeelReference = std::array<std::array<float, 16>, 3>;

int stepOf (int offset) { return ((int) std::lround (offset / (double) stepTicks) % 16 + 16) % 16; }

FeelReference feelReference (const groove::Groove& g)
{
    FeelReference sum {}, count {};
    for (int b : g.steadyBars)
        for (auto& h : g.bars[(size_t) b])
            if (const int f = feelFamily (h.piece); f >= 0)
            {
                sum[(size_t) f][(size_t) stepOf (h.offset)] += h.velocity;
                count[(size_t) f][(size_t) stepOf (h.offset)] += 1.0f;
            }
    for (size_t f = 0; f < 3; ++f)
        for (size_t k = 0; k < 16; ++k)
            sum[f][k] = count[f][k] > 0.0f ? sum[f][k] / count[f][k] : 0.0f;
    return sum;
}

// El feel de un batería real sobre el patrón: cada golpe toma el desvío de timing del golpe de la
// misma familia en la misma semicorchea del compás que tocó, y cuánto más fuerte o flojo lo dio
// respecto a lo que suele en esa posición (la acentuación del patrón se mantiene).
// Las notas no cambian; el compás de origen cambia con cada compás, así que ninguno suena igual.
void applyFeel (std::vector<groove::Hit>& hits, const std::vector<groove::Hit>& played, const FeelReference& ref)
{
    for (auto& h : hits)
    {
        const int f = feelFamily (h.piece);
        if (f < 0)
            continue;
        const groove::Hit* best = nullptr;
        for (auto& src : played)
            if (feelFamily (src.piece) == f && std::abs (src.offset - h.offset) <= stepTicks / 2
                && (best == nullptr || std::abs (src.offset - h.offset) < std::abs (best->offset - h.offset)))
                best = &src;
        if (best == nullptr)
            continue;
        h.offset = best->offset;
        const float usual = ref[(size_t) f][(size_t) stepOf (best->offset)];
        if (usual > 0.0f)
        {
            const float ratio = juce::jlimit (0.75f, 1.25f, best->velocity / usual);
            h.velocity = (uint8_t) juce::jlimit (1, 127, juce::roundToInt (h.velocity * ratio));
        }
    }
}

// Semicorcheas donde la toma acentúa los graves en toda la sección (no en un compás suelto):
// el bombo las incorpora a su patrón. Las más claras primero.
std::vector<int> sectionKickAccents (const SongAnalysis& a, const Section& s, float follow)
{
    const int steps = a.stepsPerBar();
    std::vector<float> mean ((size_t) steps, 0.0f);
    int bars = 0;
    for (int b = s.firstBar; b < s.firstBar + s.numBars - 1; ++b) // el último compás suele llevar el fill
    {
        if (a.isSilentBar (b))
            continue;
        ++bars;
        for (int k = 0; k < steps; ++k)
            mean[(size_t) k] += a.stepLow[(size_t) (b * steps + k)];
    }
    const int maxAdded = follow < 0.3f ? 0 : follow < 0.8f ? 1 : 2;
    if (bars < 2 || maxAdded == 0)
        return {};
    float avg = 0.0f;
    for (auto& m : mean)
        avg += (m /= (float) bars) / (float) steps;

    const float threshold = juce::jmax (0.65f + 0.3f * (1.0f - follow), 1.6f * avg);
    const int stride = follow > 0.8f ? 1 : 2;
    std::vector<int> out;
    for (int k = 0; k < steps; k += stride)
        if (mean[(size_t) k] >= threshold)
            out.push_back (k);
    std::sort (out.begin(), out.end(), [&] (int x, int y) { return mean[(size_t) x] > mean[(size_t) y]; });
    if ((int) out.size() > maxAdded)
        out.resize ((size_t) maxAdded);
    return out;
}

// Cambios por tramos (los pide el agente), encima de lo generado y en el orden en que se pidieron.
// Un golpe cuenta como dentro del tramo por su sitio en la rejilla, no por su microtiming.
void applyEdits (Performance& perf, const SongAnalysis& a, const Params& p, Repertoire& repertoire)
{
    const double origin = p.firstBar * (double) a.beatsPerBar;
    constexpr double slack = 0.125; // media semicorchea: el feel puede adelantar un golpe del tramo
    auto inside = [] (const DrumHit& h, double from, double to) { return h.beat >= from - slack && h.beat < to - slack; };
    auto levelAt = [&] (double takeBeat)
    {
        const int bar = (int) (takeBeat / a.beatsPerBar);
        for (auto& s : a.sections)
            if (bar >= s.firstBar && bar < s.firstBar + s.numBars)
                return sectionLevel (s, p);
        return 0.5f;
    };
    auto keepOnly = [&] (double from, double to, auto keep)
    {
        perf.hits.erase (std::remove_if (perf.hits.begin(), perf.hits.end(), [&] (const DrumHit& h)
                         { return inside (h, from, to) && ! keep (h.piece); }), perf.hits.end());
    };
    auto accent = [&] (double at, float velocity)
    {
        // Crash con bombo; el plato que marcaba el tiempo en ese golpe se quita
        perf.hits.erase (std::remove_if (perf.hits.begin(), perf.hits.end(), [&] (const DrumHit& h)
                         { return std::abs (h.beat - at) < slack && kit::isTimeKeeper (h.piece); }), perf.hits.end());
        perf.hits.push_back ({ at, kit::Crash, velocity });
        perf.hits.push_back ({ at, kit::Kick, velocity * 0.95f });
    };

    for (size_t i = 0; i < a.edits.size(); ++i)
    {
        const auto& e = a.edits[i];
        const double from = origin + e.fromBeat, to = origin + e.toBeat;
        const float level = levelAt (e.fromBeat);
        switch (e.action)
        {
            case EditAction::Silence:     keepOnly (from, to, [] (int) { return false; }); break;
            case EditAction::KickOnly:    keepOnly (from, to, [] (int piece) { return piece == kit::Kick; }); break;
            case EditAction::CymbalsOnly: keepOnly (from, to, [] (int piece) { return kit::isTimeKeeper (piece); }); break;
            case EditAction::NoSnare:     keepOnly (from, to, [] (int piece) { return piece != kit::Snare && piece != kit::SideStick; }); break;
            case EditAction::Stop: // parón: golpe con la banda y silencio hasta el final del tramo
                keepOnly (from, to, [] (int) { return false; });
                accent (from, juce::jlimit (0.6f, 1.0f, 0.55f + 0.5f * level));
                break;
            case EditAction::Crash:
                accent (from, juce::jlimit (0.6f, 1.0f, 0.55f + 0.5f * level));
                break;
            case EditAction::Fill:
            {
                // Termina donde acaba el tramo; hasta 4 tiempos, como los fills de final de sección
                const int beats = juce::jlimit (1, 4, (int) std::lround (to - from));
                const double start = to - beats;
                keepOnly (start, to, [] (int) { return false; });
                const int subdivision = p.style == groove::Shuffle ? 3 : a.bpm > 150.0 ? 2 : 4;
                const int firstTick = (4 - beats) * ticksPerBeat;
                const auto figure = repertoire.fill (beats, subdivision, (int) (i % 2));
                for (auto& h : makeFill (beats, subdivision, level, p.complexity > 0.5f, figure))
                    perf.hits.push_back ({ start + (h.offset - firstTick) / (double) ticksPerBeat, h.piece, h.velocity / 127.0f });
                break;
            }
            case EditAction::CountIn:
            {
                // Cuenta con el pie: charles pisado en cada tiempo, cada vez algo más fuerte
                keepOnly (from, to, [] (int) { return false; });
                const double first = std::ceil (from - 1.0e-9);
                const int count = juce::jmax (1, (int) std::ceil (to - first - 1.0e-9));
                for (int k = 0; k < count; ++k)
                    perf.hits.push_back ({ first + k, kit::HatPedal, 0.5f + 0.3f * (float) k / (float) juce::jmax (1, count - 1) });
                break;
            }
            case EditAction::LeadIn: // lo toca el generador en su sitio
                break;
            case EditAction::Dynamics:
                for (auto& h : perf.hits)
                    if (inside (h, from, to))
                        h.velocity = juce::jlimit (0.02f, 1.0f, h.velocity * (1.0f + e.amount));
                break;
        }
    }
    // Nada antes del compás de la toma (como en el resto del generador)
    for (auto& h : perf.hits)
        h.beat = juce::jmax (origin, h.beat);
}

// Deriva lenta: todo el kit se adelanta o se atrasa a la vez durante unos compases, como un batería
// real (no solo un desvío suelto por golpe). Un valor por tiempo, en negras, que cambia poco a poco
// (proceso AR(1) que olvida en unos 4 compases). Con humanize 0.5, unos 6 ms de desviación típica
// y nunca más de ±9 ms, para no descuadrarse con la banda. Medido contra un batería real en el #41.
std::vector<double> slowDrift (const SongAnalysis& a, const Params& p, double beatsPerSecond)
{
    const double sigmaMs = 12.0 * p.humanize;
    std::vector<double> out ((size_t) a.numBars * 4 + 1, 0.0);
    if (sigmaMs <= 0.0)
        return out;
    juce::Random rng ((juce::int64) p.seed * 104729 + 3);
    const double keep = std::exp (-1.0 / 16.0);
    const double step = std::sqrt (1.0 - keep * keep);
    auto gauss = [&rng]
    {
        double sum = 0.0; // suma de uniformes: casi normal, con media 0 y varianza 1
        for (int i = 0; i < 12; ++i)
            sum += rng.nextDouble();
        return sum - 6.0;
    };
    double x = gauss();
    for (auto& v : out)
    {
        v = juce::jlimit (-1.5, 1.5, x) * sigmaMs / 1000.0 * beatsPerSecond;
        x = keep * x + step * gauss();
    }
    return out;
}

// La deriva en un punto de la toma (en negras desde su primer compás), interpolando entre tiempos
double driftAt (const std::vector<double>& drift, double beat)
{
    const double pos = juce::jlimit (0.0, (double) drift.size() - 1.0, beat);
    const auto i = (size_t) pos;
    const double frac = pos - (double) i;
    return i + 1 < drift.size() ? drift[i] + frac * (drift[i + 1] - drift[i]) : drift[i];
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
    // Cada parte como la toca un batería: la estrofa se contiene y el estribillo se abre, aunque en la
    // toma (una guitarra sola, por ejemplo) suenen parecidos
    const float role = s.role == SectionRole::Verse ? -0.08f
                     : s.role == SectionRole::Chorus ? 0.08f
                     : s.role == SectionRole::Bridge ? -0.04f : 0.0f;
    return juce::jlimit (0.0f, 1.0f, 0.125f + 0.75f * s.energy + 0.9f * (p.intensity - 0.5f) + role + s.intensityOffset);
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
    const auto drift = slowDrift (a, p, beatsPerSecond);
    // El batería se pone donde va la toma (no donde va el clic) y el feel se suma encima
    const double feelBeats = (a.timingOffsetMs + p.feelMs) / 1000.0 * beatsPerSecond;
    const bool tripletGrid = p.style == groove::Shuffle;
    const bool backbeatStyle = p.style == groove::Rock || p.style == groove::Pop || p.style == groove::HipHop || p.style == groove::Shuffle;
    // Con complejidad baja o media, el patrón de manual; con mucha (o en funk y latino), grooves del dataset
    const bool basic = backbeatStyle && p.complexity < 0.85f;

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
    Repertoire repertoire (p.seed);
    // El adorno de toms es para el tipo de sección más fuerte
    int tomKey = -1;
    float tomLevel = 0.45f;
    for (auto& [key, lv] : levelByKey)
        if (lv.first / (float) lv.second > tomLevel)
        {
            tomLevel = lv.first / (float) lv.second;
            tomKey = key;
        }
    // Apertura del charles: un punto intermedio que va cambiando poco a poco, compás a compás
    juce::Random hatRng ((juce::int64) p.seed * 61 + 7);
    float hatBase = 0.2f;
    const int steps = a.stepsPerBar();

    // Compases de entrada que pidió el músico (lead_in): el batería toca aunque la toma calle,
    // como cuando arranca antes que la banda
    std::vector<bool> leadIn ((size_t) a.numBars, false);
    for (auto& e : a.edits)
        if (e.action == EditAction::LeadIn)
            for (int b = juce::jmax (0, (int) std::floor (e.fromBeat / a.beatsPerBar));
                 b < juce::jmin (a.numBars, (int) std::ceil (e.toBeat / a.beatsPerBar - 1.0e-9)); ++b)
                leadIn[(size_t) b] = true;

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
        // Un parón calla, salvo que se le suba la intensidad: entonces toca la versión ligera
        // Un patrón pedido para este tipo de sección se toca entero, aunque sea un parón o una intro floja
        enum class Mode { Tacet, Light, Full };
        const bool intro = s.role == SectionRole::Intro;
        const bool isBreak = s.role == SectionRole::Break;
        const auto* pattern = a.patternFor (s.role);
        const bool ownPattern = pattern != nullptr && pattern->part == (int) s.role;
        const Mode sectionMode = ownPattern ? Mode::Full
                        : isBreak ? (s.intensityOffset > 0.0f ? Mode::Light : Mode::Tacet)
                        : (intro && level < 0.3f) ? Mode::Tacet
                        : (level < 0.3f || (intro && level < 0.45f)) ? Mode::Light
                        : Mode::Full;
        const auto& ref = ((intro || isBreak) && ! isLast) ? a.sections[si + 1] : s;
        const auto choice = choices[keyOf (ref)];
        const auto& g = *choice.groove;

        PerformedSection info;
        info.firstBar = p.firstBar + s.firstBar;
        info.numBars = s.numBars;
        const auto playedName = pattern != nullptr ? std::string ("pattern") : g.name;
        info.grooveName = sectionMode == Mode::Tacet ? "tacet" : sectionMode == Mode::Light ? playedName + " (light)" : playedName;
        // Con patrón: sus pasos mandan (rejilla de tresillos si es de 12) y no se le añaden adornos
        // ni bombos de los acentos; el feel del batería real sí, para que no suene a caja de ritmos
        const bool triplets = pattern != nullptr ? pattern->stepsPerBar == 12 : tripletGrid;
        const bool ornaments = basic && pattern == nullptr;

        const auto followSteps = sectionKickAccents (a, s, p.followAccents);
        const auto feelRef = feelReference (g);

        for (int i = 0; i < s.numBars; ++i)
        {
            const int bar = s.firstBar + i;
            const bool entry = leadIn[(size_t) bar];
            if (a.isSilentBar (bar) && ! entry)
                continue;
            // En la entrada, la versión ligera del groove que viene (o el completo si ya tocaba así)
            const Mode mode = entry && sectionMode != Mode::Full ? Mode::Light : sectionMode;
            // Último compás de la entrada: anacrusa de un tiempo hacia la banda
            const bool entryEnd = entry && (bar + 1 >= a.numBars || ! leadIn[(size_t) bar + 1]);

            // Un batería mantiene su patrón: el de manual, o dos compases del groove en bucle
            std::vector<groove::Hit> hits;
            if (pattern != nullptr)
            {
                hits = pattern->bar (i);
                const auto& steady = g.steadyBars;
                applyFeel (hits, g.bars[(size_t) steady[(size_t) ((choice.start + i) % (int) steady.size())]], feelRef);
            }
            else if (basic)
            {
                hits = basicBar (level, p.complexity, tripletGrid, i % 2 == 1);
                const auto& steady = g.steadyBars;
                applyFeel (hits, g.bars[(size_t) steady[(size_t) ((choice.start + i) % (int) steady.size())]], feelRef);
            }
            else
            {
                const auto& steady = g.steadyBars;
                hits = g.bars[(size_t) steady[(size_t) ((choice.start + i % 2) % (int) steady.size())]];
            }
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
                // Una estrofa floja mantiene el 2 y el 4, pero en el aro (side stick)
                const bool rimOnBackbeat = s.role == SectionRole::Verse;
                hits.erase (std::remove_if (hits.begin(), hits.end(), [&] (auto& h)
                {
                    const bool kickOnOneOrThree = h.piece == kit::Kick
                        && (std::abs (h.offset) < stepTicks / 2 || std::abs (h.offset - 2 * ticksPerBeat) < stepTicks / 2);
                    const bool backbeat = rimOnBackbeat && h.piece == kit::Snare && h.velocity >= 60
                        && (std::abs (h.offset - ticksPerBeat) < stepTicks / 2 || std::abs (h.offset - 3 * ticksPerBeat) < stepTicks / 2);
                    return ! (kit::isTimeKeeper (h.piece) || kickOnOneOrThree || backbeat);
                }), hits.end());
                for (auto& h : hits)
                {
                    if (h.piece == kit::Snare)
                        h.piece = kit::SideStick;
                    h.velocity = (uint8_t) juce::jmax (1, h.velocity * 3 / 4);
                }
            }

            std::vector<groove::Hit> fillHits; // con su propio volumen: crece hacia la sección siguiente

            // Fill en el último compás, según la transición:
            // sube la energía -> 2 tiempos (4 si sube mucho y se pide complejidad); baja -> remate de 1 tiempo o nada
            const bool fillBar = (s.fill && i == s.numBars - 1 && ! isLast && ! nextStartsSilent) || (entryEnd && bar + 1 < a.numBars);
            if (fillBar && entryEnd && ! (i == s.numBars - 1 && ! isLast))
            {
                // La entrada acaba dentro de la sección: la banda entra en el compás siguiente
                const int subdivision = triplets ? 3 : (a.bpm > 150.0 || p.complexity < 0.25f) ? 2 : 4;
                const int from = 3 * ticksPerBeat - stepTicks / 4;
                hits.erase (std::remove_if (hits.begin(), hits.end(), [&] (auto& h) { return h.offset >= from; }), hits.end());
                fillHits = makeFill (1, subdivision, juce::jmax (0.45f, level), false, repertoire.fill (1, subdivision, 0));
                info.hasFill = true;
            }
            else if (fillBar)
            {
                const auto& next = a.sections[si + 1];
                const float rise = next.energy - s.energy;
                int fillBeats = rise > 0.4f && p.complexity > 0.65f && mode == Mode::Full ? 4
                              : rise > -0.15f ? 2
                              : rise > -0.35f ? 1 : 0;
                if (next.role == SectionRole::Chorus && s.role != SectionRole::Chorus)
                    fillBeats = juce::jmax (fillBeats, 2); // al estribillo se entra con un fill
                if (mode != Mode::Full)
                    fillBeats = juce::jmin (fillBeats, 1); // anacrusa o remate corto
                if (entryEnd)
                    fillBeats = juce::jmax (fillBeats, 1); // la entrada siempre acaba en anacrusa
                if (fillBeats > 0)
                {
                    const int subdivision = triplets ? 3 : (a.bpm > 150.0 || p.complexity < 0.25f) ? 2 : 4;
                    // Al bajar de energía el remate es más suave
                    const float fillLevel = rise < -0.15f ? level * 0.7f : juce::jmax (level, sectionLevel (next, p));
                    const int from = (4 - fillBeats) * ticksPerBeat - stepTicks / 4;
                    hits.erase (std::remove_if (hits.begin(), hits.end(), [&] (auto& h) { return h.offset >= from; }), hits.end());
                    // Cada transición tiene su figura; la reservada, para entrar al estribillo
                    const int slot = next.role == SectionRole::Chorus && s.role != SectionRole::Chorus
                                       ? Repertoire::IntoChorus : next.label % 2;
                    fillHits = makeFill (fillBeats, subdivision, fillLevel, p.complexity > 0.5f && rise > 0.0f,
                                         repertoire.fill (fillBeats, subdivision, slot));
                    info.hasFill = true;
                }
            }

            // Adorno cada 4 compases, siempre el mismo en la sección y solo de caja y bombo (lo que
            // suena con el resto del patrón): bombo que anticipa el 1, caja en el «4 a» o arrastre
            // de caja en el 4 (dos semicorcheas que crecen hacia el compás siguiente)
            // En la sección más fuerte, algunos finales de frase llevan el adorno de toms del tema; la
            // mano derecha deja el charles para tocarlos
            const bool phraseEnd = mode == Mode::Full && i % 4 == 3 && ! fillBar;
            if (ornaments && phraseEnd && keyOf (s) == tomKey && repertoire.takeTomResource())
            {
                const int fig = repertoire.tomFigure;
                const int at = fig == 0 ? 2 * ticksPerBeat + stepTicks : 3 * ticksPerBeat + ticksPerBeat / 2;
                hits.erase (std::remove_if (hits.begin(), hits.end(), [&] (auto& h)
                            { return kit::isTimeKeeper (h.piece) && h.offset >= at - stepTicks / 2 && h.offset < at + (fig == 0 ? 1 : 2) * stepTicks - stepTicks / 2; }),
                            hits.end());
                if (fig == 0)
                    hits.push_back ({ (int16_t) at, kit::TomFloor, 92 });
                else
                {
                    hits.push_back ({ (int16_t) at, (uint8_t) (fig == 1 ? kit::TomHigh : kit::TomFloor), 90 });
                    hits.push_back ({ (int16_t) (at + stepTicks), kit::TomFloor, 100 });
                    if (fig == 2 && ! hasPieceNear (hits, at, stepTicks / 2, { kit::Kick }))
                        hits.push_back ({ (int16_t) at, kit::Kick, 96 });
                }
            }
            else if (ornaments && phraseEnd)
            {
                juce::Random orn ((juce::int64) p.seed * 31 + keyOf (s));
                const int kind = orn.nextInt (3);
                const int beat4 = 3 * ticksPerBeat;
                const int off8 = tripletGrid ? ticksPerBeat * 2 / 3 : ticksPerBeat / 2;
                const int last = tripletGrid ? ticksPerBeat * 5 / 6 : 3 * stepTicks;
                auto removeSnareGhosts = [&]
                {
                    hits.erase (std::remove_if (hits.begin(), hits.end(), [&] (auto& h)
                                { return h.piece == kit::Snare && h.offset > beat4 && h.velocity < 60; }), hits.end());
                };
                if (kind == 0 && ! hasPieceNear (hits, beat4 + off8, stepTicks * 3 / 2, { kit::Kick }))
                    hits.push_back ({ (int16_t) (beat4 + off8), kit::Kick, 94 });
                else if (kind == 1)
                {
                    removeSnareGhosts();
                    hits.push_back ({ (int16_t) (beat4 + last), kit::Snare, 72 });
                }
                else
                {
                    removeSnareGhosts();
                    hits.push_back ({ (int16_t) (beat4 + off8), kit::Snare, 64 });
                    hits.push_back ({ (int16_t) (beat4 + last), kit::Snare, 80 });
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
            if (backbeatStyle && pattern == nullptr && mode == Mode::Full && ! hasPieceNear (hits, 0, stepTicks / 2, { kit::Kick }))
                hits.push_back ({ 0, kit::Kick, 100 });

            // El bombo sigue los acentos que se repiten en la sección (no en el fill, ni encima de la caja)
            if (! fillBar && mode == Mode::Full && pattern == nullptr)
                for (int k : followSteps)
                {
                    const int tick = k * stepTicks;
                    if (! hasPieceNear (hits, tick, stepTicks * 3 / 2, { kit::Kick })
                        && ! hasPieceNear (hits, tick, stepTicks / 2, { kit::Snare, kit::SideStick }))
                        hits.push_back ({ (int16_t) tick, kit::Kick, 96 });
                }

            // Dinámica: compases más fuertes que la media de la sección suenan más. El preestribillo
            // crece hacia el estribillo.
            const float build = s.role == SectionRole::PreChorus && s.numBars > 1 ? 0.85f + 0.3f * (float) i / (float) (s.numBars - 1) : 1.0f;
            const float barGain = juce::jlimit (0.5f, 1.25f, (0.6f + 0.6f * level + 0.25f * (a.barEnergy[(size_t) bar] - s.energy)) * build);
            // El charles abre y cierra poco: un punto intermedio que cambia despacio, algo más cerrado en
            // los tiempos y más suelto en los contratiempos; se abre en el «y» del 4 al cerrar la frase
            hatBase = juce::jlimit (0.12f, 0.35f, hatBase + 0.14f * hatRng.nextFloat() - 0.07f);
            const int hatPhraseTick = 3 * ticksPerBeat + (triplets ? ticksPerBeat * 2 / 3 : ticksPerBeat / 2);
            const auto groovePart = hits.size();
            hits.insert (hits.end(), fillHits.begin(), fillHits.end());
            for (size_t hi = 0; hi < hits.size(); ++hi)
            {
                const auto& h = hits[hi];
                const float gain = hi < groovePart ? barGain : 1.0f;
                const int g16 = (int) std::lround (h.offset / (double) stepTicks) * stepTicks;
                const int g3 = (int) std::lround (h.offset / (ticksPerBeat / 3.0)) * (ticksPerBeat / 3);
                const int grid = (triplets && std::abs (h.offset - g3) < std::abs (h.offset - g16)) ? g3 : g16;
                const double offset = grid + (double) (h.offset - grid) * (double) timingScale;

                DrumHit d;
                d.piece = h.piece;
                // Nada antes del compás de la toma: al dar a play ahí no sonaría y el MIDI lo pondría en el tick 0
                d.beat = juce::jmax (p.firstBar * 4.0,
                                     (p.firstBar + bar) * 4.0 + offset / ticksPerBeat + feelBeats
                                         + driftAt (drift, bar * 4.0 + offset / ticksPerBeat)
                                         + jitterBeats * (2.0 * jitterRng.nextDouble() - 1.0));
                d.velocity = juce::jlimit (0.02f, 1.0f, h.velocity / 127.0f * gain
                                                         * (1.0f + velJitter * (2.0f * jitterRng.nextFloat() - 1.0f)));
                if (h.piece == kit::HatClosed)
                {
                    const float o = phraseEnd && grid == hatPhraseTick ? repertoire.phraseOpen
                                  : hatBase + (grid % ticksPerBeat == 0 ? -0.05f : 0.03f);
                    d.openness = juce::jlimit (0.0f, 1.0f, mode == Mode::Full ? o : 0.5f * o);
                }
                perf.hits.push_back (d);
            }
        }
        perf.sections.push_back (info);
    }

    applyEdits (perf, a, p, repertoire);
    perf.sort();
    return perf;
}
} // namespace generator
