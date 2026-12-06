// Prueba el plugin entero sin DAW: analiza una toma con un tempo dado, simula
// el transporte de Ableton y escribe
//   - <salida>/bateria.wav: solo la batería
//   - <salida>/mezcla.wav: batería + toma
//   - <salida>/bateria.mid: lo que se exportaría a Ableton
//   - <salida>/panel.png: captura de la interfaz
//
// Uso: Render <audio> <bpm> <carpeta salida> [estilo 0-5] [compás en la captura]
// Con DG_LISTEN=1 la toma entra por el sidechain, como en Ableton, en vez de cargarse como fichero.
// Con DG_AUDIO_BENCH=1 mide el coste de audio en vez de renderizar (DG_ROOM=0..1: knob Sala).
// Con DG_MCP_WAIT=<s> se queda abierto esos segundos tras analizar, para probar ghost-drummer-mcp.
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "export/MidiExport.h"
#include "analysis/Structure.h"
#include "i18n/Strings.h"
#include "mix/DrumBus.h"
#include "ui/SongView.h"

namespace
{
struct FakePlayHead : juce::AudioPlayHead
{
    double bpm = 120.0, ppq = 0.0;
    bool playing = true;

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (bpm);
        p.setPpqPosition (ppq);
        p.setIsPlaying (playing);
        p.setTimeSignature (TimeSignature { 4, 4 });
        return p;
    }
};

void pump (int ms)
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil (ms);
}

// Coste del audio como lo ve el medidor de Ableton: por cada tamaño de buffer, la media y el
// peor bloque respecto al tiempo que dura el bloque (si un bloque tarda más, se oye un corte)
void benchAudio (DrummerProcessor& proc, FakePlayHead& head, double bpm, double seconds)
{
    const double rate = 48000.0;
    std::cout << "  audio a 48 kHz (sonando | parado), media y peor bloque en % del tiempo del bloque:\n";
    for (int block : { 64, 128, 256, 512 })
    {
        proc.prepareToPlay (rate, block);
        pump (300); // la sala carga su respuesta en segundo plano
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        const double budgetMs = 1000.0 * block / rate;
        for (bool playing : { true, false })
        {
            head.playing = playing;
            head.ppq = 0.0;
            double total = 0.0, worst = 0.0;
            const int blocks = (int) (seconds * rate / block);
            for (int i = 0; i < blocks; ++i)
            {
                head.ppq = i * block / rate * bpm / 60.0;
                midi.clear();
                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                proc.processBlock (buf, midi);
                const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
                total += ms;
                if (i > 10) // los primeros bloques calientan cachés
                    worst = juce::jmax (worst, ms);
            }
            std::cout << (playing ? "    buffer " + juce::String (block).paddedLeft (' ', 3) + ": " : " | ")
                      << juce::String (100.0 * total / (blocks * budgetMs), 2) << " % media, "
                      << juce::String (100.0 * worst / budgetMs, 1) << " % peor";
        }
        std::cout << "\n";
    }
}

// La vista de la canción dentro del editor
juce::Component* findSongView (juce::Component& c)
{
    for (auto* child : c.getChildren())
    {
        if (dynamic_cast<SongView*> (child) != nullptr)
            return child;
        if (auto* found = findSongView (*child))
            return found;
    }
    return nullptr;
}

bool writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double rate)
{
    f.deleteFile();
    std::unique_ptr<juce::OutputStream> out (f.createOutputStream().release());
    juce::WavAudioFormat wav;
    auto w = wav.createWriterFor (out, juce::AudioFormatWriterOptions{}.withSampleRate (rate).withNumChannels (b.getNumChannels()).withBitsPerSample (24));
    return w != nullptr && w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}
} // namespace

int main (int argc, char* argv[])
{
    if (argc < 4)
    {
        std::cerr << "Uso: Render <audio> <bpm> <carpeta salida> [estilo 0-5] [compás en la captura]\n";
        return 1;
    }
    juce::ScopedJuceInitialiser_GUI gui;
    if (const char* lang = std::getenv ("DG_LANG")) // en o es: idioma de la captura (por defecto, el del sistema)
        i18n::setLanguage (lang);
    const auto cwd = juce::File::getCurrentWorkingDirectory();
    const auto input = cwd.getChildFile (argv[1]);
    const double bpm = juce::String (argv[2]).getDoubleValue();
    const auto outDir = cwd.getChildFile (argv[3]);
    outDir.createDirectory();

    auto proc = std::make_unique<DrummerProcessor>();
    if (argc > 4)
        if (auto* style = proc->params.getParameter ("style"))
            style->setValueNotifyingHost (style->convertTo0to1 (juce::String (argv[4]).getFloatValue()));

    // El host avisa del tempo antes de analizar (como Ableton con el transporte parado)
    FakePlayHead head;
    head.bpm = bpm;
    head.playing = false;
    proc->setPlayHead (&head);
    const double rate = 44100.0;
    const int block = 512;
    proc->setPlayConfigDetails (0, 2, rate, block);
    proc->prepareToPlay (rate, block);
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    proc->processBlock (buf, midi);

    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    if (std::getenv ("DG_LISTEN") != nullptr)
    {
        // Como en Ableton: la toma entra por el sidechain mientras suena, y al parar se analiza sola
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (juce::AudioChannelSet::stereo());
        layout.outputBuses.add (juce::AudioChannelSet::stereo());
        if (! proc->setBusesLayout (layout))
        {
            std::cerr << "El plugin no acepta el sidechain\n";
            return 1;
        }
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> takeReader (formats.createReaderFor (input));
        if (takeReader == nullptr)
            return 1;
        const double takeRate = takeReader->sampleRate; // Ableton iría a la frecuencia del proyecto
        proc->prepareToPlay (takeRate, block);
        head.playing = true;
        for (juce::int64 pos = 0; pos < takeReader->lengthInSamples; pos += block)
        {
            head.ppq = (double) pos / takeRate * bpm / 60.0;
            takeReader->read (&buf, 0, block, pos, true, true);
            midi.clear();
            proc->processBlock (buf, midi);
            if (pos == 0)
                pump (250); // que el plugin vea sonar el transporte, como en tiempo real
        }
        head.playing = false;
        buf.clear();
        proc->processBlock (buf, midi);
        for (int i = 0; i < 40 && proc->getStatus() != DrummerProcessor::Status::Analysing; ++i)
            pump (50); // el plugin mira cada 100 ms si Ableton ha parado
        proc->prepareToPlay (rate, block);
    }
    else
        proc->analyseFile (input);
    for (int i = 0; i < 1200 && proc->getStatus() == DrummerProcessor::Status::Analysing; ++i)
        pump (50);
    std::cout << proc->getStatusText() << " (" << juce::roundToInt (juce::Time::getMillisecondCounterHiRes() - t0) << " ms)\n";
    if (proc->getStatus() != DrummerProcessor::Status::Ready)
        return 1;
    pump (100); // regenerar tras cambiar parámetros
    if (const char* wait = std::getenv ("DG_MCP_WAIT")) // se queda abierto para probar ghost-drummer-mcp contra él
    {
        std::cout << "MCP en " << juce::String (wait).getIntValue() << " s" << std::endl;
        pump (juce::String (wait).getIntValue() * 1000);
    }

    const auto& a = proc->getAnalysis();
    if (std::getenv ("DG_DEBUG") != nullptr) // curva de novedad y energía por compás
    {
        auto nov = structure::novelty (structure::selfSimilarity (a), a.barEnergy, 4);
        for (int b = 0; b < a.numBars; ++b)
            std::cout << b + 1 << ":" << juce::String (nov[(size_t) b], 2) << "/" << juce::String (a.barEnergy[(size_t) b], 2)
                      << (b % 8 == 7 ? "\n" : "  ");
        std::cout << "\n";
        for (int b = 0; b < juce::jmin (8, a.numBars); ++b) // graves por semicorchea en los primeros compases
        {
            std::cout << "  graves c" << b + 1 << ":";
            for (int k = 0; k < a.stepsPerBar(); ++k)
                std::cout << " " << juce::String (a.stepLow[(size_t) (b * a.stepsPerBar() + k)], 1);
            std::cout << "\n";
        }
    }
    std::cout << "  desfase de la toma: " << a.timingOffsetMs << " ms\n";
    for (auto& s : a.sections)
        std::cout << "  " << a.letterFor (s) << " " << roleName (s.role) << ": compases " << s.firstBar + 1 << "-"
                  << s.firstBar + s.numBars << ", energía " << juce::roundToInt (s.energy * 100) << "%"
                  << (s.fill ? ", fill" : "") << (s.crash ? ", crash" : "") << "\n";
    auto perf = proc->getPerformance();
    std::cout << "  " << perf->hits.size() << " golpes\n";

    // Coste de audio como en Ableton: 48 kHz, buffers de 64 a 512, % del tiempo de cada bloque
    // (media y percentil 99: el bench no va en un hilo de tiempo real) sonando y parado (tras 2 s, cuando se ha apagado la cola). DG_ROOM=0..1: knob Sala
    if (std::getenv ("DG_AUDIO_BENCH") != nullptr)
    {
        if (const char* r = std::getenv ("DG_ROOM"))
            if (auto* room = proc->params.getParameter ("room"))
                room->setValueNotifyingHost (juce::String (r).getFloatValue());
        const double benchRate = 48000.0;
        for (int size : { 64, 128, 256, 512 })
        {
            proc->setPlayConfigDetails (0, 2, benchRate, size);
            proc->prepareToPlay (benchRate, size);
            pump (500); // la sala se carga en segundo plano
            juce::AudioBuffer<float> b (2, size);
            auto run = [&] (bool playing, double seconds, double skipSeconds)
            {
                head.playing = playing;
                const int blocks = (int) (seconds * benchRate / size), skip = (int) (skipSeconds * benchRate / size);
                double sum = 0.0;
                std::vector<double> times;
                for (int k = 0; k < blocks; ++k)
                {
                    head.ppq = k * size / benchRate * bpm / 60.0;
                    b.clear();
                    midi.clear();
                    const auto t = juce::Time::getHighResolutionTicks();
                    proc->processBlock (b, midi);
                    const double ms = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t) * 1000.0;
                    if (k >= skip)
                    {
                        sum += ms;
                        times.push_back (ms);
                    }
                }
                std::sort (times.begin(), times.end());
                const double worst = times[(size_t) ((double) times.size() * 0.99)];
                const double blockMs = size / benchRate * 1000.0;
                return juce::String (100.0 * sum / (blocks - skip) / blockMs, 2) + " % / " + juce::String (100.0 * worst / blockMs, 1) + " %";
            };
            const auto playing = run (true, 60.0, 0.0);
            const auto stopped = run (false, 20.0, 2.0);
            std::cout << "  bench " << size << ": sonando " << playing << ", parado " << stopped << std::endl;
        }
        return 0;
    }

    // Reproducción simulada desde el compás 1
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (input));
    const int len = (int) (reader->lengthInSamples * rate / reader->sampleRate) + (int) (2 * rate);
    juce::AudioBuffer<float> drums (2, len);
    drums.clear();
    head.playing = true;
    for (int pos = 0; pos < len; pos += block)
    {
        const int n = juce::jmin (block, len - pos);
        juce::AudioBuffer<float> b (2, n);
        b.clear(); // la entrada (sidechain) comparte canales con la salida: en silencio, como en un host
        head.ppq = pos / rate * bpm / 60.0;
        midi.clear();
        proc->processBlock (b, midi);
        for (int ch = 0; ch < 2; ++ch)
            drums.copyFrom (ch, pos, b, ch, 0, n);
    }

    // Mezcla con la toma (si está a otra frecuencia se avisa: no se remuestrea)
    juce::AudioBuffer<float> original ((int) reader->numChannels, (int) reader->lengthInSamples);
    reader->read (&original, 0, original.getNumSamples(), 0, true, true);

    // La toma se remuestrea a la frecuencia del render
    const double ratio = reader->sampleRate / rate;
    juce::AudioBuffer<float> take (original.getNumChannels(), (int) (original.getNumSamples() / ratio));
    for (int ch = 0; ch < take.getNumChannels(); ++ch)
    {
        juce::LagrangeInterpolator interp;
        interp.process (ratio, original.getReadPointer (ch), take.getWritePointer (ch), take.getNumSamples());
    }
    // Toma y batería a un nivel parecido (RMS), como en una mezcla de maqueta
    const int common = juce::jmin (take.getNumSamples(), len);
    const float drumsRms = drums.getRMSLevel (0, 0, common), takeRms = take.getRMSLevel (0, 0, common);
    const float takeGain = takeRms > 0.0f ? 1.1f * drumsRms / takeRms : 1.0f;
    juce::AudioBuffer<float> mix (drums);
    for (int ch = 0; ch < 2; ++ch)
        mix.addFrom (ch, 0, take, juce::jmin (ch, take.getNumChannels() - 1), 0, common, takeGain);
    const float peak = mix.getMagnitude (0, mix.getNumSamples());
    if (peak > 0.98f)
        mix.applyGain (0.98f / peak);

    writeWav (outDir.getChildFile ("bateria.wav"), drums, rate);
    writeWav (outDir.getChildFile ("mezcla.wav"), mix, rate);
    midiexport::writeFile (*perf, outDir.getChildFile ("bateria.mid"));

    // Captura de la interfaz con el cursor en un compás
    head.playing = true;
    head.ppq = (argc > 5 ? juce::String (argv[5]).getDoubleValue() - 1.0 : 6.0) * 4.0;
    juce::AudioBuffer<float> b (2, block);
    b.clear();
    midi.clear();
    proc->processBlock (b, midi);
    std::unique_ptr<juce::AudioProcessorEditor> editor (proc->createEditor());
    editor->setSize (1100, 600);
    pump (200);
    if (std::getenv ("DG_BENCH") != nullptr) // coste de la interfaz mientras suena (pantalla Retina, x2)
    {
        auto* songView = findSongView (*editor);
        const int frames = 30;
        double full = 0.0, real = 0.0;
        for (int i = 0; i < frames; ++i)
        {
            const auto before = editor->getLocalArea (songView, songView->getLocalBounds());
            head.ppq += 0.1;
            b.clear();
            proc->processBlock (b, midi);
            pump (40); // el temporizador del editor mueve el cursor

            juce::Image frame (juce::Image::ARGB, editor->getWidth() * 2, editor->getHeight() * 2, true);
            {
                juce::Graphics g (frame);
                g.addTransform (juce::AffineTransform::scale (2.0f));
                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                editor->paintEntireComponent (g, true);
                full += juce::Time::getMillisecondCounterHiRes() - t0;
            }
            {
                // Lo que macOS repinta de verdad: solo las zonas marcadas como cambiadas (el cursor)
                juce::RectangleList<int> dirty;
                const float bar = (float) (head.ppq / 4.0);
                const auto& a = proc->getAnalysis();
                const int lanesLeft = before.getX() + SongView::labelWidth + 12;
                const int lanesWidth = before.getWidth() - SongView::labelWidth - 12;
                const int xNow = lanesLeft + juce::roundToInt (lanesWidth * bar / juce::jmax (1, a.numBars));
                const int xPrev = lanesLeft + juce::roundToInt (lanesWidth * (bar - 0.025f) / juce::jmax (1, a.numBars));
                dirty.add ({ xPrev - 3, before.getY(), 6, before.getHeight() });
                dirty.add ({ xNow - 3, before.getY(), 6, before.getHeight() });
                juce::Graphics g (frame);
                g.addTransform (juce::AffineTransform::scale (2.0f));
                g.reduceClipRegion (dirty);
                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                editor->paintEntireComponent (g, true);
                real += juce::Time::getMillisecondCounterHiRes() - t0;
            }
        }
        std::cout << "  interfaz: " << juce::String (full / frames, 2) << " ms por fotograma completo, "
                  << juce::String (real / frames, 2) << " ms por fotograma real (solo el cursor), a 30 fps\n";

        benchAudio (*proc, head, bpm, 20.0);
    }
    auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
    auto png = outDir.getChildFile ("panel.png");
    png.deleteFile();
    juce::FileOutputStream pngOut (png);
    juce::PNGImageFormat().writeImageToStream (img, pngOut);
    editor.reset();
    proc->setPlayHead (nullptr);

    std::cout << "Escrito en " << outDir.getFullPathName() << "\n";
    return 0;
}
