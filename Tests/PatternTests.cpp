#include "generator/Generator.h"
#include "core/Kit.h"
#include <set>

namespace
{
groove::Library library()
{
    groove::Library lib;
    juce::FileInputStream in (juce::File (DG_RESOURCES_DIR).getChildFile ("grooves.bin"));
    lib.read (in);
    return lib;
}

// Estrofa (8 compases, con fill al final) y estribillo (8), acento grave en la semicorchea 6
SongAnalysis song()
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
    a.sections = { { 0, 8, 0, SectionRole::Verse, 0.4f, true, false, 0.0f },
                   { 8, 8, 1, SectionRole::Chorus, 0.9f, false, true, 0.0f } };
    return a;
}

groove::Pattern pattern (std::initializer_list<std::pair<const char*, const char*>> rows, int part = groove::Pattern::wholeSong)
{
    juce::NamedValueSet named;
    for (auto& [piece, steps] : rows)
        named.set (piece, steps);
    juce::String error;
    auto p = groove::parsePattern (named, error);
    jassert (p.has_value());
    p->part = part;
    return *p;
}

// Semicorcheas donde suena una pieza en un compás (sin microtiming: humanize 0)
std::set<int> steps (const Performance& perf, int bar, int piece)
{
    std::set<int> out;
    for (auto& h : perf.hits)
        if (h.piece == piece && h.beat >= bar * 4.0 - 0.1 && h.beat < bar * 4.0 + 3.9)
            out.insert ((int) std::lround ((h.beat - bar * 4.0) * 4.0));
    return out;
}

std::set<int> pieces (const Performance& perf, int bar)
{
    std::set<int> out;
    for (auto& h : perf.hits)
        if (h.beat >= bar * 4.0 - 0.1 && h.beat < bar * 4.0 + 3.9)
            out.insert (h.piece);
    return out;
}
} // namespace

class PatternTests : public juce::UnitTest
{
public:
    PatternTests() : juce::UnitTest ("Patrones del agente", "GhostDrummer") {}

    void runTest() override
    {
        auto parse = [] (std::initializer_list<std::pair<const char*, juce::var>> rows, juce::String& error)
        {
            juce::NamedValueSet named;
            for (auto& [piece, steps] : rows)
                named.set (piece, steps);
            return groove::parsePattern (named, error);
        };

        beginTest ("Lee lo que escribe el agente");
        {
            juce::String error;
            auto p = parse ({ { "kick", "x... .... x.x. ...." }, { "snare", "....|X...|....|X..." } }, error);
            expect (p.has_value(), error);
            expectEquals (p->stepsPerBar, 16);
            expectEquals (p->numBars, 1);
            const auto hits = p->bar (0);
            expectEquals ((int) hits.size(), 5);
            expect (std::any_of (hits.begin(), hits.end(), [] (auto& h) { return h.piece == kit::Snare && h.offset == 4 * 120 && h.velocity > 110; }),
                    "X es un acento en su semicorchea");

            p = parse ({ { "hihat", "x.xx.xx.xx.x" } }, error);
            expect (p.has_value() && p->stepsPerBar == 12 && p->numBars == 1, "12 pasos: tresillos de corchea");
            expectEquals ((int) p->bar (0)[1].offset, 2 * 160);

            p = parse ({ { "kick", "x-------x-------x---------x-----" }, { "snare", "----o---x-------" "----x-------x---" } }, error);
            expect (p.has_value() && p->numBars == 2, "32 pasos: dos compases");
            expectEquals ((int) p->bar (1).size(), 4);
            expectEquals ((int) p->bar (2).size(), (int) p->bar (0).size()); // en bucle
        }

        beginTest ("Lo que no puede tocar lo dice con el motivo");
        {
            juce::String error;
            expect (! parse ({ { "cowbell", "x..............." } }, error) && error.contains ("Unknown piece"));
            expect (! parse ({ { "kick", "x..1............" } }, error) && error.contains ("only X"));
            expect (! parse ({ { "kick", "x..............." }, { "snare", "....x..." } }, error) && error.contains ("same number"));
            expect (! parse ({ { "kick", "x........" } }, error) && error.contains ("16 steps"));
            expect (! parse ({ { "kick", "................" } }, error) && error.contains ("no hits"));
            expect (! parse ({ { "kick", 3 } }, error) && error.contains ("string"));
            expect (! parse ({}, error));
        }

        const auto lib = library();
        generator::Params params;
        params.humanize = 0.0f;

        beginTest ("En toda la canción: toca el patrón tal cual, sin bombos ni adornos añadidos");
        {
            auto a = song();
            a.patterns = { pattern ({ { "kick", "x.........x....." }, { "snare", "....x.......x..." } }) };
            const auto perf = generator::generate (a, lib, params);
            for (int bar : { 1, 2, 10, 13 })
            {
                expect (steps (perf, bar, kit::Kick) == std::set<int> { 0, 10 }, "bombo del patrón en el compás " + juce::String (bar));
                expect (steps (perf, bar, kit::Snare) == std::set<int> { 4, 12 }, "caja del patrón en el compás " + juce::String (bar));
                expect (pieces (perf, bar) == std::set<int> { kit::Kick, kit::Snare }, "y nada más");
            }
            expectEquals (juce::String (perf.sections[0].grooveName), juce::String ("pattern"));
        }

        beginTest ("Fills, crash y cambios por tramos siguen funcionando encima");
        {
            auto a = song();
            a.patterns = { pattern ({ { "kick", "x.........x....." }, { "snare", "....x.......x..." } }) };
            a.edits = { { 4 * 4.0, 5 * 4.0, EditAction::Silence, 0.0f } };
            const auto perf = generator::generate (a, lib, params);
            expect (perf.sections[0].hasFill, "fill al final de la estrofa");
            expect (pieces (perf, 7).size() > 2 || steps (perf, 7, kit::Snare).size() > 2, "el último compás de la estrofa lleva el fill");
            expect (perf.sections[1].hasCrash && ! steps (perf, 8, kit::Crash).empty(), "crash al entrar en el estribillo");
            expect (pieces (perf, 4).empty(), "el silencio pedido en el compás 5");
        }

        beginTest ("Solo en un tipo de sección; el resto sigue con el estilo");
        {
            auto a = song();
            a.patterns = { pattern ({ { "kick", "x.x...x.x.x....." }, { "ride", "x.x.x.x.x.x.x.x." } }, (int) SectionRole::Chorus) };
            const auto perf = generator::generate (a, lib, params);
            expect (steps (perf, 10, kit::Kick) == std::set<int> { 0, 2, 6, 8, 10 });
            expect (pieces (perf, 10) == std::set<int> { kit::Kick, kit::Ride });
            expect (steps (perf, 2, kit::Snare).count (4) == 1 && pieces (perf, 2).count (kit::HatClosed) == 1, "la estrofa, con el groove del estilo");
            expect (perf.sections[0].grooveName != "pattern");

            // El de una parte manda sobre el de la canción
            a.patterns.push_back (pattern ({ { "kick", "x...x...x...x..." } }));
            const auto both = generator::generate (a, lib, params);
            expect (steps (both, 10, kit::Kick) == std::set<int> { 0, 2, 6, 8, 10 });
            expect (steps (both, 2, kit::Kick) == std::set<int> { 0, 4, 8, 12 });
        }

        beginTest ("Un patrón de dos compases se alterna; uno de tresillos va en su rejilla");
        {
            auto a = song();
            a.patterns = { pattern ({ { "kick", "x.......x......." "x.x.......x....." } }) };
            auto perf = generator::generate (a, lib, params);
            expect (steps (perf, 2, kit::Kick) == std::set<int> { 0, 8 });
            expect (steps (perf, 3, kit::Kick) == std::set<int> { 0, 2, 10 });

            a.patterns = { pattern ({ { "hihat", "x.xx.xx.xx.x" } }) };
            perf = generator::generate (a, lib, params);
            int onTriplets = 0, hats = 0;
            for (auto& h : perf.hits)
                if (h.piece == kit::HatClosed && h.beat >= 8.0 && h.beat < 12.0)
                {
                    ++hats;
                    const double third = (h.beat - 8.0) * 3.0;
                    onTriplets += std::abs (third - std::round (third)) < 0.01 ? 1 : 0;
                }
            expectEquals (hats, 8);
            expectEquals (onTriplets, hats);
        }

        beginTest ("Se guarda con la canción");
        {
            auto a = song();
            a.patterns = { pattern ({ { "kick", "x.........x....." }, { "snare", "....x.......x..." } }, (int) SectionRole::Chorus) };
            juce::MemoryOutputStream out;
            a.write (out);
            SongAnalysis b;
            juce::MemoryInputStream in (out.getData(), out.getDataSize(), false);
            expect (b.read (in));
            expectEquals ((int) b.patterns.size(), 1);
            expectEquals (b.patterns[0].part, (int) SectionRole::Chorus);
            expect (b.patterns[0].rows == a.patterns[0].rows);
            expect (b.patternFor (SectionRole::Chorus) != nullptr && b.patternFor (SectionRole::Verse) == nullptr);
        }
    }
};

static PatternTests patternTests;
