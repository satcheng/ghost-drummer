#include "SyntheticSong.h"
#include "analysis/AudioAnalyzer.h"
#include "analysis/Structure.h"

namespace
{
const std::vector<int> chordA { 60, 64, 67 };      // Do mayor
const std::vector<int> chordB { 57, 62, 65, 69 };  // Re menor con La grave

SongAnalysis analyseVerseChorus (double offsetSeconds = 0.0)
{
    // Estrofa (A, floja, bombo en 1 y 3) / estribillo (B, fuerte, bombo sincopado) x2
    std::vector<synth::Part> parts {
        { 8, chordA, 0.4f, { 0, 8 } },
        { 8, chordB, 1.0f, { 0, 6, 8, 14 } },
        { 8, chordA, 0.4f, { 0, 8 } },
        { 8, chordB, 1.0f, { 0, 6, 8, 14 } },
    };
    auto audio = synth::render (parts, 120.0, 44100.0, offsetSeconds);
    analysis::Options opt;
    opt.bpm = 120.0;
    auto a = analysis::analyze (audio, 44100.0, opt);
    structure::detectSections (a);
    return a;
}
} // namespace

class AnalysisTests : public juce::UnitTest
{
public:
    AnalysisTests() : juce::UnitTest ("Análisis", "GhostDrummer") {}

    void runTest() override
    {
        auto a = analyseVerseChorus();

        beginTest ("Compases y rejilla");
        expectEquals (a.numBars, 32);
        expectEquals ((int) a.stepAccent.size(), 32 * 16);

        beginTest ("Acentos graves en su semicorchea");
        // Compás 2 (estrofa): golpes en 0 y 8, nada en 4
        expectGreaterThan (a.stepLow[(size_t) (2 * 16 + 0)], 0.5f);
        expectGreaterThan (a.stepLow[(size_t) (2 * 16 + 8)], 0.5f);
        expectLessThan (a.stepLow[(size_t) (2 * 16 + 4)], 0.2f);
        // Compás 10 (estribillo): síncopa en 6
        expectGreaterThan (a.stepLow[(size_t) (10 * 16 + 6)], 0.5f);
        expectLessThan (a.stepLow[(size_t) (10 * 16 + 5)], 0.2f);

        beginTest ("Desfase de la toma respecto al clic");
        expectWithinAbsoluteError (a.timingOffsetMs, 0.0f, 4.0f);
        for (double off : { -0.030, 0.020 })
        {
            auto shifted = analyseVerseChorus (off);
            expectWithinAbsoluteError (shifted.timingOffsetMs, (float) (off * 1000.0), 4.0f);
            // Los acentos se leen sobre la rejilla desplazada: siguen en su semicorchea
            expectGreaterThan (shifted.stepLow[(size_t) (10 * 16 + 6)], 0.5f);
            expectLessThan (shifted.stepLow[(size_t) (10 * 16 + 5)], 0.2f);
        }

        beginTest ("Energía por compás");
        expectGreaterThan (a.barEnergy[10], a.barEnergy[2] + 0.2f);

        beginTest ("Secciones: fronteras cada 8 compases");
        expectEquals ((int) a.sections.size(), 4);
        if (a.sections.size() == 4)
        {
            for (int i = 0; i < 4; ++i)
            {
                expectEquals (a.sections[(size_t) i].firstBar, i * 8);
                expectEquals (a.sections[(size_t) i].numBars, 8);
            }

            beginTest ("Secciones: repeticiones con la misma etiqueta y papel");
            expectEquals (a.sections[0].label, a.sections[2].label);
            expectEquals (a.sections[1].label, a.sections[3].label);
            expect (a.sections[0].label != a.sections[1].label);
            expect (a.sections[1].role == SectionRole::Chorus);
            expect (a.sections[0].role == SectionRole::Verse);

            beginTest ("Ajustes iniciales de fill y crash");
            expect (! a.sections[0].crash);
            expect (a.sections[1].crash);
            expect (a.sections[0].fill);
            expect (! a.sections[3].fill);
        }

        beginTest ("Canción completa: intro, puente y cola final");
        {
            const std::vector<int> intro { 48, 55, 60, 64 }, bridge { 52, 59, 64, 67 };
            std::vector<synth::Part> parts {
                { 4, intro, 0.15f, { 0 } },
                { 8, chordA, 0.4f, { 0, 8 } },
                { 8, chordB, 1.0f, { 0, 6, 8, 14 } },
                { 8, chordA, 0.4f, { 0, 8 } },
                { 8, chordB, 1.0f, { 0, 6, 8, 14 } },
                { 4, bridge, 0.5f, { 0, 10 } },
                { 8, chordB, 1.0f, { 0, 6, 8, 14 } },
                { 1, chordB, 0.03f, {} }, // cola casi en silencio (bug: aplastaba la novedad)
            };
            analysis::Options opt;
            opt.bpm = 110.0;
            auto song = analysis::analyze (synth::render (parts, 110.0, 44100.0), 44100.0, opt);
            structure::detectSections (song);
            const std::vector<int> starts { 0, 4, 12, 20, 28, 36, 40 };
            expectEquals ((int) song.sections.size(), (int) starts.size());
            if (song.sections.size() == starts.size())
            {
                for (size_t i = 0; i < starts.size(); ++i)
                    expectEquals (song.sections[i].firstBar, starts[i]);
                expect (song.sections[0].role == SectionRole::Intro);
                expect (song.sections[5].role == SectionRole::Bridge);
                expect (song.sections[2].role == SectionRole::Chorus && song.sections[6].role == SectionRole::Chorus);
                expect (song.sections[1].role == SectionRole::Verse);
            }
        }

        beginTest ("Guardar y recuperar el análisis");
        juce::MemoryOutputStream out;
        a.write (out);
        SongAnalysis b;
        juce::MemoryInputStream in (out.getData(), out.getDataSize(), false);
        expect (b.read (in));
        expectEquals (b.numBars, a.numBars);
        expectEquals ((int) b.sections.size(), (int) a.sections.size());
        expectEquals (b.stepLow[(size_t) (10 * 16 + 6)], a.stepLow[(size_t) (10 * 16 + 6)]);
        expectEquals (b.timingOffsetMs, a.timingOffsetMs);

        beginTest ("Datos corruptos no se aceptan");
        juce::MemoryBlock junk (out.getData(), out.getDataSize() / 2);
        juce::MemoryInputStream bad (junk, false);
        SongAnalysis c;
        expect (! c.read (bad) || ! c.isValid());

        // El análisis viaja dentro del proyecto de Ableton: un proyecto ajeno puede traerlo manipulado
        beginTest ("Un análisis manipulado no se acepta");
        {
            auto roundTrip = [] (const SongAnalysis& s, SongAnalysis& r)
            {
                juce::MemoryOutputStream o;
                s.write (o);
                juce::MemoryInputStream i (o.getData(), o.getDataSize(), false);
                return r.read (i);
            };
            auto rejects = [&] (const juce::String& what, std::function<void (SongAnalysis&)> tamper)
            {
                auto t = a;
                tamper (t);
                SongAnalysis r;
                expect (! roundTrip (t, r), what);
            };
            rejects ("sección fuera de la canción", [] (SongAnalysis& t) { t.sections.back().numBars += 50; });
            rejects ("sección que empieza antes de la toma", [] (SongAnalysis& t) { t.sections.front().firstBar = -3; });
            rejects ("sección vacía", [] (SongAnalysis& t) { t.sections.front().numBars = 0; });
            rejects ("secciones solapadas", [] (SongAnalysis& t) { t.sections[1].firstBar -= 1; });
            rejects ("etiqueta negativa", [] (SongAnalysis& t) { t.sections.front().label = -7; });
            rejects ("onda de otro tamaño", [] (SongAnalysis& t) { t.wave.resize (3); });
            rejects ("compás distinto de 4/4", [] (SongAnalysis& t) { t.beatsPerBar = 3; });

            auto t = a;
            t.barEnergy[0] = std::numeric_limits<float>::quiet_NaN();
            t.stepAccent[5] = std::numeric_limits<float>::infinity();
            t.sections.front().intensityOffset = std::numeric_limits<float>::quiet_NaN();
            t.bpm = std::numeric_limits<double>::quiet_NaN();
            SongAnalysis r;
            expect (! roundTrip (t, r), "tempo no finito");
            t.bpm = a.bpm;
            expect (roundTrip (t, r), "valores no finitos se limpian, no tiran el análisis");
            expect (std::isfinite (r.barEnergy[0]) && std::isfinite (r.stepAccent[5]) && std::isfinite (r.sections.front().intensityOffset));
        }

        beginTest ("Silencio y audio muy corto");
        juce::AudioBuffer<float> tiny (1, 100);
        tiny.clear();
        expect (! analysis::analyze (tiny, 44100.0, {}).isValid());
    }
};

static AnalysisTests analysisTests;
