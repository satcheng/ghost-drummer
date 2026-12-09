#include "generator/Generator.h"
#include "export/MidiExport.h"
#include "core/Kit.h"
#include <map>
#include <numeric>
#include <set>

namespace
{
groove::Library loadLibrary()
{
    groove::Library lib;
    juce::FileInputStream in (juce::File (DG_RESOURCES_DIR).getChildFile ("grooves.bin"));
    lib.read (in);
    return lib;
}

// Análisis a mano: 16 compases, estrofa (8) y estribillo (8), acento grave en la semicorchea 6
SongAnalysis makeAnalysis()
{
    SongAnalysis a;
    a.bpm = 100.0;
    a.numBars = 16;
    a.stepAccent.assign (16 * 16, 0.1f);
    a.stepLow.assign (16 * 16, 0.05f);
    for (int bar = 0; bar < 16; ++bar)
        a.stepLow[(size_t) (bar * 16 + 6)] = 1.0f;
    a.barEnergy.assign (16, 0.4f);
    for (int bar = 8; bar < 16; ++bar)
        a.barEnergy[(size_t) bar] = 0.9f;
    a.barLevelDb.assign (16, -20.0f);
    a.barFeatures.assign (16, {});
    a.wave.assign (16 * wavePointsPerBar, 0.5f);

    Section verse { 0, 8, 0, SectionRole::Verse, 0.4f, true, false, 0.0f };
    Section chorus { 8, 8, 1, SectionRole::Chorus, 0.9f, false, true, 0.0f };
    a.sections = { verse, chorus };
    return a;
}

// Una canción de unos 3 minutos a 81 BPM (como la multipista del #41): estrofa y estribillo de 8
// compases que se alternan
SongAnalysis makeLongAnalysis()
{
    auto a = makeAnalysis();
    a.bpm = 81.0;
    a.numBars = 64;
    a.stepAccent.assign (64 * 16, 0.1f);
    a.stepLow.assign (64 * 16, 0.05f);
    a.barLevelDb.assign (64, -20.0f);
    a.barFeatures.assign (64, {});
    a.wave.assign (64 * wavePointsPerBar, 0.5f);
    a.barEnergy.assign (64, 0.4f);
    a.sections.clear();
    for (int i = 0; i < 8; ++i)
    {
        const bool chorus = i % 2 == 1;
        for (int b = 0; b < 8; ++b)
            a.barEnergy[(size_t) (i * 8 + b)] = chorus ? 0.9f : 0.4f;
        a.sections.push_back ({ i * 8, 8, chorus ? 1 : 0, chorus ? SectionRole::Chorus : SectionRole::Verse,
                                chorus ? 0.9f : 0.4f, ! chorus, chorus, 0.0f });
    }
    return a;
}

// Qué se toca en un compás: (pieza, semicorchea), sin volumen ni microtiming
std::set<std::pair<int, int>> barPattern (const Performance& p, int bar)
{
    std::set<std::pair<int, int>> out;
    const double from = bar * 4.0;
    for (auto& h : p.hits)
        if (h.beat >= from - 0.1 && h.beat < from + 3.9)
            out.insert ({ h.piece, (int) std::lround ((h.beat - from) * 4.0) });
    return out;
}

bool hasHit (const Performance& p, int piece, double beat, double tolerance)
{
    return std::any_of (p.hits.begin(), p.hits.end(), [&] (auto& h)
                        { return h.piece == piece && std::abs (h.beat - beat) <= tolerance; });
}

// Microtiming del bombo y la caja frente a la rejilla de semicorcheas, en ms, medido como en la
// multipista del #41: desviación típica, correlación entre golpes seguidos de la misma pieza y
// cuánto se mueve la media cada 10 s (la deriva)
struct TimingStats { double sd = 0, lag1 = 0, driftSd = 0; };

TimingStats timingStats (const Performance& perf, double bpm)
{
    const double msPerBeat = 60000.0 / bpm;
    std::map<int, std::vector<double>> byPiece;
    std::map<int, std::pair<double, int>> byWindow;
    std::vector<double> all;
    for (auto& h : perf.hits)
        if (h.piece == kit::Kick || h.piece == kit::Snare)
        {
            const double d = (h.beat - std::round (h.beat * 4.0) / 4.0) * msPerBeat;
            byPiece[h.piece].push_back (d);
            all.push_back (d);
            auto& w = byWindow[(int) (h.beat * msPerBeat / 10000.0)];
            w.first += d;
            w.second++;
        }
    TimingStats t;
    if (all.size() < 3)
        return t;
    const double mean = std::accumulate (all.begin(), all.end(), 0.0) / (double) all.size();
    for (auto d : all)
        t.sd += (d - mean) * (d - mean);
    t.sd = std::sqrt (t.sd / (double) all.size());
    for (auto& [piece, dev] : byPiece)
    {
        const double m = std::accumulate (dev.begin(), dev.end(), 0.0) / (double) dev.size();
        double var = 0, cov = 0;
        for (size_t i = 0; i < dev.size(); ++i)
        {
            var += (dev[i] - m) * (dev[i] - m);
            if (i > 0)
                cov += (dev[i] - m) * (dev[i - 1] - m);
        }
        t.lag1 += var > 0 ? cov / var / (double) byPiece.size() : 0.0;
    }
    for (auto& [w, sum] : byWindow)
        t.driftSd += std::pow (sum.first / sum.second - mean, 2.0);
    t.driftSd = std::sqrt (t.driftSd / (double) byWindow.size());
    return t;
}
} // namespace

class GeneratorTests : public juce::UnitTest
{
public:
    GeneratorTests() : juce::UnitTest ("Generador", "GhostDrummer") {}

    void runTest() override
    {
        beginTest ("La biblioteca de grooves carga");
        const auto lib = loadLibrary();
        expectGreaterThan ((int) lib.grooves.size(), 500);
        for (int s = 0; s < groove::NumStyles; ++s)
        {
            const int beats = (int) std::count_if (lib.grooves.begin(), lib.grooves.end(),
                                                   [&] (auto& g) { return g.style == s && ! g.isFill; });
            expectGreaterThan (beats, 10, groove::styleNames[(size_t) s]);
        }

        const auto a = makeAnalysis();
        generator::Params p;
        p.humanize = 0.0f; // cuantizado: posiciones exactas
        p.firstBar = 2;

        beginTest ("Determinista con la misma semilla");
        auto p1 = generator::generate (a, lib, p);
        auto p2 = generator::generate (a, lib, p);
        expectEquals ((int) p1.hits.size(), (int) p2.hits.size());
        expect (! p1.hits.empty());
        bool same = p1.hits.size() == p2.hits.size();
        for (size_t i = 0; same && i < p1.hits.size(); ++i)
            same = juce::exactlyEqual (p1.hits[i].beat, p2.hits[i].beat) && p1.hits[i].piece == p2.hits[i].piece;
        expect (same);

        beginTest ("Golpes dentro de la canción y ordenados");
        const double start = p.firstBar * 4.0, end = (p.firstBar + a.numBars) * 4.0;
        for (auto& h : p1.hits)
        {
            expectGreaterOrEqual (h.beat, start - 0.25);
            expectLessThan (h.beat, end + 0.25);
            expectGreaterThan (h.velocity, 0.0f);
            expectLessOrEqual (h.velocity, 1.0f);
        }
        expect (std::is_sorted (p1.hits.begin(), p1.hits.end(), [] (auto& x, auto& y) { return x.beat < y.beat; }));

        beginTest ("Crash al entrar en el estribillo, no en la estrofa");
        expect (hasHit (p1, kit::Crash, (p.firstBar + 8) * 4.0, 0.01));
        expect (! hasHit (p1, kit::Crash, p.firstBar * 4.0, 0.01));
        expect (hasHit (p1, kit::Kick, (p.firstBar + 8) * 4.0, 0.01));

        beginTest ("Fill al final de la estrofa");
        expect (p1.sections.size() == 2 && p1.sections[0].hasFill && ! p1.sections[1].hasFill);

        beginTest ("El bombo sigue el acento de la toma");
        int followed = 0;
        for (int bar = 0; bar < 7; ++bar) // el compás 7 es el fill
            followed += hasHit (p1, kit::Kick, (p.firstBar + bar) * 4.0 + 1.5, 0.26) ? 1 : 0; // a una semicorchea como mucho
        expectEquals (followed, 7);

        beginTest ("Sin seguir acentos, el bombo es el del groove");
        auto pNoFollow = p;
        pNoFollow.followAccents = 0.0f;
        auto p3 = generator::generate (a, lib, pNoFollow);
        int kicks1 = 0, kicks3 = 0;
        for (auto& h : p1.hits) kicks1 += h.piece == kit::Kick;
        for (auto& h : p3.hits) kicks3 += h.piece == kit::Kick;
        expectGreaterOrEqual (kicks1, kicks3);

        beginTest ("Feel: por detrás retrasa todo");
        auto pLate = p;
        pLate.feelMs = 20.0f;
        auto p4 = generator::generate (a, lib, pLate);
        expect (p4.hits.size() == p1.hits.size());
        if (p4.hits.size() == p1.hits.size())
            expectWithinAbsoluteError (p4.hits[0].beat - p1.hits[0].beat, 0.020 * 100.0 / 60.0, 1.0e-6);

        beginTest (juce::String::fromUTF8 ("Toma por delante y feel delante: el primer golpe suena al dar a play en el compás de la toma"));
        {
            auto aEarly = makeAnalysis();
            aEarly.timingOffsetMs = -15.0f;
            aEarly.sections[0].crash = true;
            auto pEarly = p;
            pEarly.feelMs = -10.0f;
            const auto perf = generator::generate (aEarly, lib, pEarly);
            const double origin = pEarly.firstBar * 4.0;
            expect (! perf.hits.empty());
            for (auto& h : perf.hits)
                expectGreaterOrEqual (h.beat, origin, juce::String::fromUTF8 ("ningún golpe antes del compás de la toma"));
            // Lo que toca processBlock al arrancar en el compás de la toma
            bool crash = false, kick = false;
            for (auto i = perf.firstHitAtOrAfter (origin); i < perf.hits.size() && perf.hits[i].beat < origin + 0.05; ++i)
            {
                crash = crash || perf.hits[i].piece == kit::Crash;
                kick = kick || perf.hits[i].piece == kit::Kick;
            }
            expect (crash, juce::String::fromUTF8 ("suena el crash del compás 1"));
            expect (kick, juce::String::fromUTF8 ("suena el bombo del compás 1"));
        }

        beginTest ("Más intensidad, más fuerte");
        auto avgVel = [] (const Performance& perf)
        {
            double s = 0.0;
            for (auto& h : perf.hits) s += h.velocity;
            return s / (double) juce::jmax ((size_t) 1, perf.hits.size());
        };
        auto pSoft = p, pLoud = p;
        pSoft.intensity = 0.1f;
        pLoud.intensity = 0.9f;
        expectGreaterThan (avgVel (generator::generate (a, lib, pLoud)), avgVel (generator::generate (a, lib, pSoft)));

        beginTest ("Compases en silencio no llevan batería");
        auto silent = a;
        silent.barLevelDb[3] = -80.0f;
        auto p5 = generator::generate (silent, lib, p);
        const double b3 = (p.firstBar + 3) * 4.0;
        expect (std::none_of (p5.hits.begin(), p5.hits.end(), [&] (auto& h) { return h.beat >= b3 + 0.1 && h.beat < b3 + 3.9; }));

        beginTest (juce::String::fromUTF8 ("Un parón calla, y con intensidad de sección toca suave"));
        {
            auto withBreak = a;
            withBreak.sections = { { 0, 6, 0, SectionRole::Verse, 0.4f, false, false, 0.0f },
                                   { 6, 2, 2, SectionRole::Break, 0.1f, false, false, 0.0f },
                                   { 8, 8, 1, SectionRole::Chorus, 0.9f, false, true, 0.0f } };
            const double from = (p.firstBar + 6) * 4.0 + 0.1, to = (p.firstBar + 8) * 4.0 - 0.1;
            auto inBreak = [&] (const Performance& perf)
            {
                return (int) std::count_if (perf.hits.begin(), perf.hits.end(), [&] (auto& h) { return h.beat >= from && h.beat < to; });
            };
            expectEquals (inBreak (generator::generate (withBreak, lib, p)), 0);
            withBreak.sections[1].intensityOffset = 0.3f;
            const auto soft = generator::generate (withBreak, lib, p);
            expectGreaterThan (inBreak (soft), 8);
            expect (std::none_of (soft.hits.begin(), soft.hits.end(), [&] (auto& h) { return h.beat >= from && h.beat < to && h.piece == kit::Snare; }),
                    "sin caja: solo platos y bombo");
        }

        beginTest ("Todos los estilos generan");
        for (int s = 0; s < groove::NumStyles; ++s)
        {
            auto ps = p;
            ps.style = (groove::Style) s;
            expect (! generator::generate (a, lib, ps).hits.empty(), groove::styleNames[(size_t) s]);
        }

        beginTest ("Con backbeat, bombo en el 1 de cada compás");
        for (auto style : { groove::Rock, groove::Pop, groove::HipHop, groove::Shuffle })
            for (uint32_t seed : { 1u, 2u, 3u, 4u, 5u })
            {
                auto ps = p;
                ps.style = style;
                ps.seed = seed;
                auto perf = generator::generate (a, lib, ps);
                for (int bar = 0; bar < a.numBars; ++bar)
                    expect (hasHit (perf, kit::Kick, (ps.firstBar + bar) * 4.0, 0.05),
                            juce::String (groove::styleNames[(size_t) style]) + " semilla " + juce::String (seed) + " compás " + juce::String (bar + 1));
            }

        beginTest ("Patrón básico: el mismo en toda la sección, con un adorno cada 4 compases");
        {
            const int b0 = p.firstBar;
            const auto base = barPattern (p1, b0);
            for (int bar : { 1, 2, 4, 5, 6 })
                expect (barPattern (p1, b0 + bar) == base, "compás " + juce::String (bar + 1));
            expect (barPattern (p1, b0 + 3) != base, "adorno en el compás 4");
            expect (base.count ({ kit::Snare, 4 }) == 1 && base.count ({ kit::Snare, 12 }) == 1);
            expect (base.count ({ kit::Kick, 0 }) == 1 && base.count ({ kit::Kick, 8 }) == 1);
            const auto chorus = barPattern (p1, b0 + 9);
            for (int bar : { 10, 13, 14 })
                expect (barPattern (p1, b0 + bar) == chorus, "estribillo, compás " + juce::String (bar + 1));
        }

        beginTest ("Feel de un batería real: el patrón básico toma su timing y su fuerza");
        {
            // Biblioteca de un solo groove: el batería toca el contratiempo del charles 30 ticks tarde
            // y la caja del 4 más fuerte en compases alternos
            groove::Library one;
            groove::Groove g;
            g.name = "rock/prueba";
            g.bpm = 100;
            for (int bar = 0; bar < 8; ++bar)
            {
                std::vector<groove::Hit> hits;
                for (int e = 0; e < 8; ++e)
                    hits.push_back ({ (int16_t) (e * 240 + (e % 2 == 1 ? 30 : 0)), kit::HatClosed, 80 });
                hits.push_back ({ 0, kit::Kick, 100 });
                hits.push_back ({ 960, kit::Kick, 100 });
                hits.push_back ({ 480, kit::Snare, 100 });
                hits.push_back ({ 1440, kit::Snare, (uint8_t) (bar % 2 == 0 ? 80 : 120) });
                g.bars.push_back (hits);
            }
            one.grooves.push_back (g);
            groove::Library::computeStats (one.grooves.back());

            auto ph = p;
            ph.humanize = 0.5f; // microtiming tal cual lo tocó
            auto perf = generator::generate (a, one, ph);
            const double barStart = (p.firstBar + 1) * 4.0;
            // Respecto al charles del tiempo anterior: la deriva lenta mueve los dos casi igual
            int late = 0;
            for (auto& h : perf.hits)
                if (h.piece == kit::HatClosed && h.beat >= barStart && h.beat < barStart + 3.9)
                {
                    const double beat = std::round (h.beat - barStart - 0.5) + barStart;
                    if (std::abs (h.beat - beat) < 0.25) // en el tiempo
                        continue;
                    for (auto& q : perf.hits)
                        if (q.piece == kit::HatClosed && std::abs (q.beat - beat) < 0.1)
                            late += std::abs (h.beat - q.beat - (0.5 + 30.0 / 480.0)) < 0.01 ? 1 : 0;
                }
            expectEquals (late, 4, "los contratiempos llegan tarde como en el groove");

            auto snare4 = [&] (int bar)
            {
                for (auto& h : perf.hits)
                    if (h.piece == kit::Snare && std::abs (h.beat - ((p.firstBar + bar) * 4.0 + 3.0)) < 0.1)
                        return h.velocity;
                return 0.0f;
            };
            expectGreaterThan (std::abs (snare4 (1) - snare4 (2)), 0.08f, "la fuerza respira como la del batería");
        }

        beginTest ("Con complejidad alta, frase de 2 compases");
        {
            const int b0 = p.firstBar;
            auto pc = p;
            pc.complexity = 0.68f;
            pc.followAccents = 0.0f; // la toma de prueba acentúa justo el «2 y» en todos los compases
            auto perf = generator::generate (a, lib, pc);
            const auto barA = barPattern (perf, b0), barB = barPattern (perf, b0 + 1);
            expect (barB != barA, "el segundo compás responde al primero");
            expect (barPattern (perf, b0 + 2) == barA && barPattern (perf, b0 + 5) == barB);
        }

        beginTest ("Patrón básico: siempre charles, nada de ride ni charles abierto sueltos");
        for (auto& h : p1.hits)
            expect (h.piece != kit::Ride && h.piece != kit::HatOpen && h.piece != kit::RideBell);

        beginTest ("Notas fantasma de caja solo con complejidad alta");
        {
            auto pGhost = p;
            pGhost.complexity = 0.68f;
            auto withGhosts = generator::generate (a, lib, pGhost);
            const int ghosts = (int) std::count_if (withGhosts.hits.begin(), withGhosts.hits.end(), [] (auto& h) { return h.piece == kit::Snare && h.velocity < 0.4f; });
            expectGreaterThan (ghosts, 10);
            const auto& simple = p1; // complejidad por defecto
            expectEquals ((int) std::count_if (simple.hits.begin(), simple.hits.end(), [&] (auto& h)
                          { return h.piece == kit::Snare && h.velocity < 0.4f && h.beat < (p.firstBar + 3) * 4.0; }), 0); // sin el adorno del compás 4
        }

        beginTest ("Grooves del dataset: dos compases en bucle");
        {
            auto pc = p;
            pc.complexity = 0.9f;
            auto perf = generator::generate (a, lib, pc);
            const int b0 = p.firstBar;
            expect (barPattern (perf, b0) == barPattern (perf, b0 + 2));
            expect (barPattern (perf, b0 + 1) == barPattern (perf, b0 + 5));
        }

        beginTest (juce::String::fromUTF8 ("Repertorio: la misma transición repite su fill con un detalle cambiado"));
        {
            // A B A B A B: tres veces el paso de estrofa a estribillo
            auto ab = makeAnalysis();
            const int n = 48;
            ab.numBars = n;
            ab.stepAccent.assign ((size_t) n * 16, 0.1f);
            ab.stepLow.assign ((size_t) n * 16, 0.05f);
            ab.barEnergy.assign ((size_t) n, 0.4f);
            ab.barLevelDb.assign ((size_t) n, -20.0f);
            ab.barFeatures.assign ((size_t) n, {});
            ab.wave.assign ((size_t) n * wavePointsPerBar, 0.5f);
            auto verse = ab.sections[0], chorus = ab.sections[1];
            chorus.fill = true;
            ab.sections.clear();
            for (int k = 0; k < 3; ++k)
            {
                verse.firstBar = 16 * k;
                chorus.firstBar = 16 * k + 8;
                ab.sections.push_back (verse);
                ab.sections.push_back (chorus);
                for (int bar = chorus.firstBar; bar < chorus.firstBar + 8; ++bar)
                    ab.barEnergy[(size_t) bar] = 0.9f;
            }
            auto perf = generator::generate (ab, lib, p);
            auto fillOf = [&] (int bar)
            {
                std::set<std::pair<int, int>> f;
                for (auto& x : barPattern (perf, p.firstBar + bar))
                    if ((x.first == kit::Snare || kit::isTom (x.first)) && x.second >= 8)
                        f.insert (x);
                return f;
            };
            auto shared = [] (const std::set<std::pair<int, int>>& x, const std::set<std::pair<int, int>>& y)
            {
                int common = 0;
                for (auto& e : x)
                    common += y.count (e) > 0 ? 1 : 0;
                return (float) common / (float) juce::jmax ((size_t) 1, juce::jmax (x.size(), y.size()));
            };
            const auto f1 = fillOf (7), f2 = fillOf (23), f3 = fillOf (39);
            expect (! f1.empty());
            expect (f1 != f2 && f2 != f3, "cada vez cambia un detalle");
            expectGreaterOrEqual (shared (f1, f2), 0.6f, "pero es la misma figura");
            expectGreaterOrEqual (shared (f1, f3), 0.6f, "pero es la misma figura");

            // El adorno de toms sale pocas veces, y solo en el estribillo
            int tomBars = 0;
            for (int bar = 0; bar < n; ++bar)
            {
                if (bar % 16 == 7) // fills
                    continue;
                bool toms = false;
                for (auto& x : barPattern (perf, p.firstBar + bar))
                    toms = toms || kit::isTom (x.first);
                if (toms)
                {
                    ++tomBars;
                    expectGreaterOrEqual (bar % 16, 8, juce::String::fromUTF8 ("toms fuera del estribillo, compás ") + juce::String (bar + 1));
                }
            }
            expectGreaterThan (tomBars, 0, juce::String::fromUTF8 ("el adorno de toms sale"));
            expectLessOrEqual (tomBars, 3, juce::String::fromUTF8 ("pero no siempre"));
        }

        beginTest (juce::String::fromUTF8 ("El charles abre y cierra con mesura"));
        {
            std::vector<float> open;
            for (auto& h : p1.hits)
                if (h.piece == kit::HatClosed)
                    open.push_back (h.openness);
            expect (! open.empty());
            std::sort (open.begin(), open.end());
            const float median = open[open.size() / 2];
            expectGreaterThan (median, 0.05f, "un punto intermedio");
            expectLessThan (median, 0.35f, juce::String::fromUTF8 ("casi siempre cerrado"));
            expectLessOrEqual (open.back(), 0.7f, "nunca abierto del todo");
            expectGreaterThan (open.back() - open.front(), 0.2f, "va cambiando");
            // Se abre al cerrar la frase: el «y» del 4 del compás 4
            float phrase = 0.0f;
            for (auto& h : p1.hits)
                if (h.piece == kit::HatClosed && std::abs (h.beat - ((p.firstBar + 3) * 4.0 + 3.5)) < 0.05)
                    phrase = h.openness;
            expectGreaterOrEqual (phrase, 0.5f);
        }


        beginTest ("Humanize: se desvía y deriva como un batería real (#41)");
        {
            // Multipista con batería real a 81 BPM: unos 10 ms de desviación típica, correlación entre
            // golpes de 0,4-0,6 y una media que se mueve unos ±10 ms cada 10 s. A oído, con tanta deriva
            // se iba con la banda: se queda algo por debajo (sin deriva, la correlación es 0)
            const auto a81 = makeLongAnalysis();
            auto ph = p;
            ph.humanize = 0.5f;
            TimingStats t;
            const int seeds = 8;
            for (uint32_t seed = 1; seed <= (uint32_t) seeds; ++seed)
            {
                ph.seed = seed;
                const auto s = timingStats (generator::generate (a81, lib, ph), a81.bpm);
                t.sd += s.sd / seeds;
                t.lag1 += s.lag1 / seeds;
                t.driftSd += s.driftSd / seeds;
            }
            logMessage ("humanize 0.5: " + juce::String (t.sd, 1) + " ms, correlación " + juce::String (t.lag1, 2)
                        + ", deriva " + juce::String (t.driftSd, 1) + " ms");
            expect (t.sd > 8.0 && t.sd < 15.0, "desviación típica");
            expectGreaterThan (t.lag1, 0.15, "golpes seguidos se parecen");
            expect (t.driftSd > 3.5 && t.driftSd < 8.0, "deriva lenta");

            ph.humanize = 0.0f;
            const auto q = timingStats (generator::generate (a81, lib, ph), a81.bpm);
            expectLessThan (q.sd, 0.5, "con humanize 0, cuantizado y sin deriva");
        }

        beginTest ("Entrada antes de la banda (#39)");
        {
            // La toma calla los dos primeros compases: la banda entra en el tercero
            auto late = makeAnalysis();
            late.barLevelDb[0] = late.barLevelDb[1] = -70.0f;
            late.barEnergy[0] = late.barEnergy[1] = 0.0f;
            late.sections = { { 0, 2, 0, SectionRole::Intro, 0.0f, true, false, 0.0f },
                              { 2, 6, 1, SectionRole::Verse, 0.4f, true, true, 0.0f },
                              { 8, 8, 2, SectionRole::Chorus, 0.9f, false, true, 0.0f } };
            const double b0 = p.firstBar * 4.0;
            auto hitsIn = [] (const Performance& perf, double from, double to)
            {
                std::vector<DrumHit> out;
                for (auto& h : perf.hits)
                    if (h.beat >= from - 0.01 && h.beat < to - 0.01)
                        out.push_back (h);
                return out;
            };

            expect (hitsIn (generator::generate (late, lib, p), b0, b0 + 8.0).empty(), "sin pedirlo, espera a la banda");

            auto withLeadIn = late;
            withLeadIn.edits.push_back ({ 0.0, 8.0, EditAction::LeadIn, 0.0f });
            const auto lead = generator::generate (withLeadIn, lib, p);
            const auto bar1 = hitsIn (lead, b0, b0 + 4.0), bar2 = hitsIn (lead, b0 + 4.0, b0 + 7.0);
            expect (! bar1.empty() && ! bar2.empty(), "toca los dos compases de entrada");
            int keepers = 0;
            for (auto& h : bar1)
            {
                keepers += kit::isTimeKeeper (h.piece) ? 1 : 0;
                expect (h.piece != kit::Crash && h.piece != kit::Snare, "groove ligero: sin crash ni caja");
            }
            expectGreaterThan (keepers, 3, "marca el tiempo con los platos");
            const auto pickup = hitsIn (lead, b0 + 7.0, b0 + 8.0);
            expect (std::any_of (pickup.begin(), pickup.end(), [] (auto& h) { return ! kit::isTimeKeeper (h.piece); }),
                    "acaba con una anacrusa hacia la banda");
            expect (hasHit (lead, kit::Crash, b0 + 8.0, 0.05), "la banda entra con crash");

            auto withCount = late;
            withCount.edits.push_back ({ 4.0, 8.0, EditAction::CountIn, 0.0f });
            const auto count = hitsIn (generator::generate (withCount, lib, p), b0, b0 + 8.0);
            expectEquals ((int) count.size(), 4, "cuenta: un golpe por tiempo en el compás 2 y nada más");
            for (size_t k = 0; k < count.size(); ++k)
            {
                expect (count[k].piece == kit::HatPedal);
                expectWithinAbsoluteError (count[k].beat, b0 + 4.0 + (double) k, 0.001);
                if (k > 0)
                    expectGreaterThan (count[k].velocity, count[k - 1].velocity, "cada vez más fuerte");
            }
        }

        beginTest ("Exportar MIDI");
        auto midi = midiexport::toMidiFile (p1);
        int noteOns = 0;
        double firstTick = 1.0e9;
        for (auto* ev : *midi.getTrack (0))
            if (ev->message.isNoteOn())
            {
                ++noteOns;
                firstTick = juce::jmin (firstTick, ev->message.getTimeStamp());
                expectEquals (ev->message.getChannel(), 10);
            }
        expectEquals (noteOns, (int) p1.hits.size());
        int pedal = 0;
        for (auto* ev : *midi.getTrack (0))
            pedal += ev->message.isControllerOfType (4) ? 1 : 0;
        expectGreaterThan (pedal, 10, "la apertura del charles va en CC4");
        expectLessThan (firstTick, (double) midiexport::ticksPerQuarter); // el clip empieza en el compás de la toma
    }
};

static GeneratorTests generatorTests;
