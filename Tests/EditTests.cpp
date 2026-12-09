#include "control/Position.h"
#include "generator/Generator.h"
#include "core/Kit.h"

namespace
{
groove::Library loadLibrary()
{
    groove::Library lib;
    juce::FileInputStream in (juce::File (DG_RESOURCES_DIR).getChildFile ("grooves.bin"));
    lib.read (in);
    return lib;
}

// 16 compases a 120 BPM (un compás = 2 s): estrofa y estribillo
SongAnalysis song()
{
    SongAnalysis a;
    a.bpm = 120.0;
    a.numBars = 16;
    a.stepAccent.assign (16 * 16, 0.1f);
    a.stepLow.assign (16 * 16, 0.05f);
    a.barEnergy.assign (16, 0.6f);
    a.barLevelDb.assign (16, -20.0f);
    a.barFeatures.assign (16, {});
    a.wave.assign (16 * wavePointsPerBar, 0.5f);
    a.sections = { { 0, 8, 0, SectionRole::Verse, 0.5f, true, false, 0.0f }, { 8, 8, 1, SectionRole::Chorus, 0.8f, false, true, 0.0f } };
    return a;
}

int countIn (const Performance& p, double from, double to, std::function<bool (int)> piece = {})
{
    return (int) std::count_if (p.hits.begin(), p.hits.end(), [&] (auto& h)
                                { return h.beat >= from && h.beat < to && (! piece || piece (h.piece)); });
}
} // namespace

class EditTests : public juce::UnitTest
{
public:
    EditTests() : juce::UnitTest ("Cambios por tramos", "GhostDrummer") {}

    void runTest() override
    {
        beginTest ("Posiciones en compases, como Ableton");
        {
            auto at = [] (const char* t) { return position::parse (t, 120.0, 4); };
            expectEquals (at ("1")->beat, 0.0);
            expect (at ("44")->wholeBar);
            expectEquals (at ("44")->beat, 172.0);
            expectEquals (at ("44.3")->beat, 174.0);
            expectEquals (at ("44.3.2")->beat, 174.25);
            expect (! at ("44.3")->wholeBar);
            for (auto bad : { "", "0", "44.5", "44.3.5", "44..3", "-3", "4a", "1.2.3.4", "abc", ":", "1:", "1:60", "1:2:3", "s", "1.5.s" })
                expect (! at (bad).has_value(), bad);
        }

        beginTest ("Posiciones en tiempo desde el inicio");
        {
            auto at = [] (const char* t) { return position::parse (t, 120.0, 4); };
            expectEquals (at ("1:32")->beat, 184.0);   // 92 s a 2 negras por segundo
            expectEquals (at ("1:32.5")->beat, 185.0);
            expectEquals (at ("92s")->beat, 184.0);
            expectEquals (at ("0:00")->beat, 0.0);
            expect (! at ("1:32")->wholeBar);
            expectEquals (position::bars (174.25, 4), juce::String ("44.3.2"));
            expectEquals (position::time (185.0, 120.0), juce::String ("1:32.5"));
        }

        const auto lib = loadLibrary();
        generator::Params p;
        auto a = song();
        const auto plain = generator::generate (a, lib, p);
        // Compás 5 de la canción = negras 16-20
        expectGreaterThan (countIn (plain, 16.0, 20.0), 4);

        beginTest ("silence y stop: nada en el tramo; stop marca el golpe");
        {
            auto b = a;
            b.edits = { { 16.0, 20.0, EditAction::Silence, 0.0f } };
            const auto silent = generator::generate (b, lib, p);
            expectEquals (countIn (silent, 15.9, 19.85), 0);
            expectEquals (countIn (silent, 8.0, 12.0), countIn (plain, 8.0, 12.0), "fuera del tramo no cambia");

            b.edits = { { 16.0, 20.0, EditAction::Stop, 0.0f } };
            const auto stop = generator::generate (b, lib, p);
            expectEquals (countIn (stop, 15.9, 16.1, [] (int x) { return x == kit::Crash; }), 1);
            expectEquals (countIn (stop, 16.1, 19.85), 0);
        }

        beginTest ("kick_only, cymbals_only y no_snare dejan solo lo suyo");
        {
            auto b = a;
            b.edits = { { 16.0, 20.0, EditAction::KickOnly, 0.0f } };
            const auto k = generator::generate (b, lib, p);
            expectGreaterThan (countIn (k, 15.9, 19.85, [] (int x) { return x == kit::Kick; }), 0);
            expectEquals (countIn (k, 15.9, 19.85, [] (int x) { return x != kit::Kick; }), 0);

            b.edits = { { 16.0, 20.0, EditAction::CymbalsOnly, 0.0f } };
            expectEquals (countIn (generator::generate (b, lib, p), 15.9, 19.85, [] (int x) { return ! kit::isTimeKeeper (x); }), 0);

            b.edits = { { 16.0, 20.0, EditAction::NoSnare, 0.0f } };
            expectEquals (countIn (generator::generate (b, lib, p), 15.9, 19.85, [] (int x) { return x == kit::Snare || x == kit::SideStick; }), 0);
        }

        beginTest ("crash y fill donde se piden");
        {
            auto b = a;
            b.edits = { { 22.0, 22.0, EditAction::Crash, 0.0f } };
            expectEquals (countIn (generator::generate (b, lib, p), 21.95, 22.05, [] (int x) { return x == kit::Crash; }), 1);

            b.edits = { { 18.0, 20.0, EditAction::Fill, 0.0f } };
            const auto fill = generator::generate (b, lib, p);
            expectGreaterThan (countIn (fill, 18.0, 20.0, [] (int x) { return x == kit::Snare || x == kit::TomHigh || x == kit::TomMid || x == kit::TomFloor; }), 3);
            expectEquals (countIn (fill, 18.0, 19.9, [] (int x) { return kit::isTimeKeeper (x); }), 0, "el fill sustituye al groove");
        }

        beginTest ("louder y softer cambian el volumen del tramo");
        {
            auto vel = [] (const Performance& perf)
            {
                double s = 0.0;
                int n = 0;
                for (auto& h : perf.hits)
                    if (h.beat >= 16.2 && h.beat < 19.8) { s += h.velocity; ++n; }
                return s / juce::jmax (1, n);
            };
            auto b = a;
            b.edits = { { 16.0, 20.0, EditAction::Dynamics, -0.4f } };
            expectLessThan (vel (generator::generate (b, lib, p)), vel (plain) * 0.8);
        }

        beginTest ("Se guardan con el proyecto y se valida lo que se lee");
        {
            auto b = a;
            b.edits = { { 16.0, 20.0, EditAction::Stop, 0.0f }, { 30.0, 34.0, EditAction::Dynamics, 0.3f } };
            juce::MemoryOutputStream out;
            b.write (out);
            SongAnalysis back;
            juce::MemoryInputStream in (out.getData(), out.getDataSize(), false);
            expect (back.read (in));
            expectEquals ((int) back.edits.size(), 2);
            expect (back.edits[1].action == EditAction::Dynamics);
            expectWithinAbsoluteError (back.edits[1].amount, 0.3f, 1e-6f);

            b.edits = { { 16.0, 999.0, EditAction::Stop, 0.0f } }; // fuera de la canción
            juce::MemoryOutputStream bad;
            b.write (bad);
            juce::MemoryInputStream badIn (bad.getData(), bad.getDataSize(), false);
            expect (! back.read (badIn));
        }
    }
};

static EditTests editTests;

#include "analysis/Structure.h"

class MusicianStructureTests : public juce::UnitTest
{
public:
    MusicianStructureTests() : juce::UnitTest ("Estructura del músico", "GhostDrummer") {}

    void runTest() override
    {
        const auto lib = loadLibrary();
        generator::Params p;

        // Toma plana: estrofa y estribillo suenan igual en el audio
        auto a = song();
        std::fill (a.barEnergy.begin(), a.barEnergy.end(), 0.6f);
        using R = SectionRole;
        structure::setSections (a, { { 0, R::Intro }, { 2, R::Verse }, { 6, R::PreChorus }, { 8, R::Chorus }, { 12, R::Verse }, { 14, R::Chorus } });

        beginTest ("Las partes del mismo tipo comparten letra; intro sin letra");
        {
            expectEquals ((int) a.sections.size(), 6);
            expect (a.structureFromMusician);
            expectEquals (a.sections[1].label, a.sections[4].label);
            expectEquals (a.sections[3].label, a.sections[5].label);
            expect (a.sections[1].label != a.sections[3].label);
            expectEquals (a.letterFor (a.sections[0]), juce::String::charToString (0x00B7));
            expectEquals (a.sections[5].numBars, 2, "la última llega al final");
            expect (a.sections[3].crash, "se entra al estribillo con crash");
            expect (! a.sections[5].fill, "la última no lleva fill");
        }

        beginTest ("La estrofa se contiene y el estribillo se abre, aunque la toma suene igual");
        {
            const auto perf = generator::generate (a, lib, p);
            auto avg = [&] (double from, double to)
            {
                double s = 0.0;
                int n = 0;
                for (auto& h : perf.hits)
                    if (h.beat >= from && h.beat < to && (h.piece == kit::Snare || h.piece == kit::Kick)) { s += h.velocity; ++n; }
                return s / juce::jmax (1, n);
            };
            expectGreaterThan (avg (32.0, 44.0), avg (8.0, 20.0) * 1.05); // estribillo (8-11) frente a estrofa (2-4)
        }

        beginTest ("Estrofa floja: side stick en el 2 y el 4");
        {
            auto quiet = p;
            quiet.intensity = 0.2f;
            const auto perf = generator::generate (a, lib, quiet);
            int rim = 0, snare = 0;
            for (auto& h : perf.hits)
                if (h.beat >= 9.0 && h.beat < 19.5)
                {
                    rim += h.piece == kit::SideStick;
                    snare += h.piece == kit::Snare;
                }
            expectGreaterThan (rim, 4);
            expectEquals (snare, 0);
        }

        beginTest ("Al estribillo se entra con fill");
        {
            const auto perf = generator::generate (a, lib, p);
            expect (std::any_of (perf.hits.begin(), perf.hits.end(), [] (auto& h)
                                 { return h.beat >= 30.0 && h.beat < 32.0 && kit::isTom (h.piece); })
                    || std::count_if (perf.hits.begin(), perf.hits.end(), [] (auto& h) { return h.beat >= 30.0 && h.beat < 32.0 && h.piece == kit::Snare; }) >= 3);
        }

        beginTest ("Se guarda quién dio la estructura");
        {
            juce::MemoryOutputStream out;
            a.write (out);
            SongAnalysis back;
            juce::MemoryInputStream in (out.getData(), out.getDataSize(), false);
            expect (back.read (in));
            expect (back.structureFromMusician);
            expect (back.sections[2].role == SectionRole::PreChorus);
        }

        beginTest ("set_part corrige una parte y deja el resto");
        {
            auto b = song(); // estrofa 0-7 y estribillo 8-15, detectadas
            b.sections[0].intensityOffset = 0.3f;  // ajuste del músico en la estrofa
            b.sections[1].intensityOffset = -0.2f; // y en el estribillo
            structure::setPart (b, 12, -1, SectionRole::Bridge); // «del 13 al final es un puente»
            expectEquals ((int) b.sections.size(), 3);
            expect (b.sections[0].role == SectionRole::Verse);
            expectWithinAbsoluteError (b.sections[0].intensityOffset, 0.3f, 1e-6f, "la estrofa no se toca");
            expectEquals (b.sections[1].firstBar, 8);
            expectEquals (b.sections[1].numBars, 4);
            expect (b.sections[2].role == SectionRole::Bridge);
            expectEquals (b.sections[2].numBars, 4);
            expect (b.structureFromMusician);

            structure::setPart (b, 2, 6, SectionRole::PreChorus); // en medio de la estrofa
            expectEquals ((int) b.sections.size(), 5);
            expect (b.sections[1].role == SectionRole::PreChorus && b.sections[1].firstBar == 2 && b.sections[1].numBars == 4);
            expect (b.sections[0].role == SectionRole::Verse && b.sections[2].role == SectionRole::Verse);
            expectEquals (b.sections[0].label, b.sections[2].label, "las dos mitades de la estrofa son la misma parte");
        }

        beginTest ("La detección automática vuelve a marcarla como detectada");
        {
            auto b = a;
            structure::detectSections (b);
            expect (! b.structureFromMusician);
        }
    }
};

static MusicianStructureTests musicianStructureTests;
