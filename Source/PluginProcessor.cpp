#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "analysis/AudioAnalyzer.h"
#include "analysis/AudioFile.h"
#include "analysis/Structure.h"
#include "export/MidiExport.h"
#include <BinaryData.h>
#include "i18n/Strings.h"
#include <unistd.h>

namespace
{
namespace id = paramid;


juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    StringArray styles;
    for (auto* s : groove::styleNames)
        styles.add (s);

    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (juce::roundToInt (v * 100)) + " %"; });
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { id::style, 1 }, "Style", styles, 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { id::intensity, 1 }, "Intensity", NormalisableRange<float> (0.0f, 1.0f), 0.5f, pct));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { id::complexity, 1 }, "Complexity", NormalisableRange<float> (0.0f, 1.0f), 0.5f, pct));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { id::feel, 1 }, "Feel", NormalisableRange<float> (-30.0f, 30.0f), 0.0f,
                                                  AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction ([] (float v, int)
                                                  {
                                                      const int ms = juce::roundToInt (v);
                                                      return ms == 0 ? String ("On the beat") : ms > 0 ? "Behind +" + String (ms) + " ms" : "Ahead " + String (ms) + " ms";
                                                  })));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { id::humanize, 1 }, "Humanize", NormalisableRange<float> (0.0f, 1.0f), 0.5f, pct));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { id::follow, 1 }, "Follow accents", NormalisableRange<float> (0.0f, 1.0f), 0.6f, pct));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { id::room, 1 }, "Room", NormalisableRange<float> (0.0f, 1.0f), 0.35f, pct));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { id::startBar, 1 }, "Start bar", 1, 512, 1));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { id::volume, 1 }, "Volume", NormalisableRange<float> (-36.0f, 6.0f), 0.0f,
                                                  AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int)
                                                  { return v <= -35.9f ? String ("Silent") : String (v, 1) + " dB"; })));

    // Mezcla. Parámetros nuevos al final: los proyectos guardados siguen leyendo los de antes
    auto db = AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int)
              { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; });
    for (auto [pid, name] : { std::pair { &id::kick, "Kick" }, { &id::snare, "Snare" }, { &id::hihat, "Hi-hat" }, { &id::toms, "Toms" }, { &id::cymbals, "Cymbals" } })
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { *pid, 1 }, String (name) + " level", NormalisableRange<float> (-24.0f, 6.0f), 0.0f, db));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { id::compression, 1 }, "Compression", NormalisableRange<float> (0.0f, 1.0f), 0.5f, pct));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { id::brightness, 1 }, "Brightness", NormalisableRange<float> (-6.0f, 6.0f), 0.0f, db));
    return l;
}

std::unique_ptr<juce::InputStream> embeddedSample (const juce::String& fileName)
{
    int size = 0;
    const auto resource = fileName.replaceCharacter ('.', '_').replaceCharacter ('-', '_');
    if (const char* data = BinaryData::getNamedResource (resource.toRawUTF8(), size))
        return std::make_unique<juce::MemoryInputStream> (data, (size_t) size, false);
    return nullptr;
}
// Nombre de la toma cuando viene del sidechain
const juce::String listenedName = "Sidechain";

} // namespace

// ---------------------------------------------------------------------------
// Análisis en segundo plano: lee el fichero, analiza y entrega el resultado
// al hilo de mensajes. Se puede cancelar (cargar otro fichero o cerrar).
class DrummerProcessor::AnalysisJob : public juce::Thread
{
public:
    AnalysisJob (DrummerProcessor& p, juce::File f, double songBpm, int songBeatsPerBar)
        : juce::Thread ("Ghost Drummer analysis"), owner (p), alive (p.alive), run_ (p.analysisRun),
          file (std::move (f)), name (file.getFileName()), bpm (songBpm), beatsPerBar (songBeatsPerBar)
    {
    }

    // Lo escuchado por el sidechain, ya en mono
    AnalysisJob (DrummerProcessor& p, analysis::MonoAudio heard, double songBpm, int songBeatsPerBar)
        : juce::Thread ("Ghost Drummer analysis"), owner (p), alive (p.alive), run_ (p.analysisRun),
          name (listenedName), bpm (songBpm), beatsPerBar (songBeatsPerBar)
    {
        preloaded = std::move (heard);
    }

    ~AnalysisJob() override { stopThread (10000); }

    void run() override
    {
        SongAnalysis result;
        juce::String error;
        {
            std::optional<analysis::MonoAudio> mono = std::move (preloaded);
            if (! mono)
            {
                juce::AudioFormatManager fm;
                fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
                if (reader == nullptr)
                    error = i18n::tr ("Can't read %1 (use WAV, AIFF, FLAC, MP3 or OGG)", file.getFileName());
                else
                    mono = analysis::readMono (*reader, error, [this] { return threadShouldExit(); });
            }
            if (mono)
            {
                analysis::Options opt;
                opt.bpm = bpm;
                opt.beatsPerBar = beatsPerBar;
                opt.shouldCancel = [this] { return threadShouldExit(); };
                result = analysis::analyze (mono->samples, mono->sampleRate, opt);
                if (! threadShouldExit())
                {
                    result.fileName = name;
                    structure::detectSections (result);
                    if (! result.isValid())
                        error = i18n::tr ("The audio is too short to analyse");
                }
            }
        }

        if (threadShouldExit())
            return;

        juce::MessageManager::callAsync ([weak = std::weak_ptr<bool> (alive), &p = owner, runId = run_, res = std::move (result), err = error]() mutable
        {
            if (weak.expired() || runId != p.analysisRun)
                return;
            if (err.isNotEmpty())
            {
                p.status = Status::Error;
                p.statusText = err;
                p.sendChangeMessage();
                return;
            }
            p.setAnalysis (std::move (res));
        });
    }

private:
    DrummerProcessor& owner;
    std::shared_ptr<bool> alive;
    int run_;
    juce::File file;
    std::optional<analysis::MonoAudio> preloaded;
    juce::String name;
    double bpm;
    int beatsPerBar;
};

// ---------------------------------------------------------------------------
DrummerProcessor::DrummerProcessor()
    : AudioProcessor (BusesProperties()
                          // Una sola entrada: el sidechain. En VST3 se marca como auxiliar
                          // (getVST3ClientExtensions); si fuera la principal, Live no le manda audio
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      params (*this, nullptr, "deGuevaraDrummer", createLayout()) // nombre anterior: así se guarda en los proyectos
{
    for (auto* p : { &id::style, &id::intensity, &id::complexity, &id::feel, &id::humanize, &id::follow, &id::startBar })
        params.addParameterListener (*p, this);
    volumeDb = params.getRawParameterValue (id::volume);
    room = params.getRawParameterValue (id::room);
    kickDb = params.getRawParameterValue (id::kick);
    snareDb = params.getRawParameterValue (id::snare);
    hihatDb = params.getRawParameterValue (id::hihat);
    tomsDb = params.getRawParameterValue (id::toms);
    cymbalsDb = params.getRawParameterValue (id::cymbals);
    compression = params.getRawParameterValue (id::compression);
    brightnessDb = params.getRawParameterValue (id::brightness);

    bridge = std::make_shared<control::Bridge> (*this);
    {
        // Un socket por instancia del plugin; ghost-drummer-mcp habla con la más reciente
        static std::atomic<int> instances { 0 };
        const auto name = juce::String ((int) ::getpid()) + "-" + juce::String (++instances) + ".sock";
        mcpServer = std::make_unique<mcp::Server> (*bridge, mcp::socketDirectory().getChildFile (name));
    }

    recorder.prepare (44100.0);
    startTimerHz (10);

    missingSamples = sampler.loadKit (embeddedSample);
    jassert (missingSamples.isEmpty());

    juce::MemoryInputStream grooves (BinaryData::grooves_bin, (size_t) BinaryData::grooves_binSize, false);
    library.read (grooves);
}

DrummerProcessor::~DrummerProcessor()
{
    // Las llamadas del agente que lleguen después reciben «The plugin has been closed.»; luego se
    // cierra el socket
    bridge->disconnect();
    mcpServer.reset();
    *alive = false;
    alive.reset();
    job.reset();
    cancelPendingUpdate();
    stopTimer();
}

void DrummerProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    if (std::abs (sampleRate - currentSampleRate) > 0.5)
        recorder.prepare (sampleRate); // otra frecuencia: lo escuchado ya no cuadra
    currentSampleRate = sampleRate;
    sampler.prepare (sampleRate);

    bus.prepare (sampleRate, samplesPerBlock);
}

bool DrummerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    auto monoOrStereo = [] (const juce::AudioChannelSet& set, bool canBeOff)
    {
        return set == juce::AudioChannelSet::stereo() || set == juce::AudioChannelSet::mono() || (canBeOff && set.isDisabled());
    };
    if (! monoOrStereo (layouts.getMainOutputChannelSet(), false) || layouts.inputBuses.size() != 1)
        return false;
    return monoOrStereo (layouts.getChannelSet (true, 0), true);
}

void DrummerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();

    // Transporte de Ableton
    bool isPlaying = false;
    std::optional<double> ppq;
    double bpm = host.bpm.load();
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            bpm = pos->getBpm().orFallback (bpm);
            isPlaying = pos->getIsPlaying();
            if (auto x = pos->getPpqPosition())
                ppq = *x;
            if (auto ts = pos->getTimeSignature())
            {
                host.numerator = ts->numerator;
                host.denominator = ts->denominator;
            }
            host.known = true;
        }
    host.bpm = bpm;
    host.playing = isPlaying;
    if (ppq)
        host.ppq = *ppq;

    // Escucha lo que entra por el sidechain, en su sitio de la canción (antes de borrar el buffer,
    // que comparte canales con la entrada)
    {
        auto* side = getBus (true, 0);
        const int channels = side != nullptr && side->isEnabled() ? side->getNumberOfChannels() : 0;
        sidechain.channels = channels;
        if (channels > 0)
        {
            const auto in = getBusBuffer (buffer, true, 0);
            sidechain.peak = juce::jmax (sidechain.peak.load(), in.getMagnitude (0, numSamples));
            if (listenEnabled.load() && isPlaying && ppq && *ppq >= 0.0 && bpm > 0.0)
                recorder.write (in, (int64_t) std::llround (*ppq * 60.0 / bpm * currentSampleRate), bpm);
        }
    }
    buffer.clear();

    // Golpes de la interpretación que caen en este bloque
    if (isPlaying && ppq)
    {
        const juce::GenericScopedTryLock<juce::SpinLock> lock (playLock);
        if (lock.isLocked() && playing != nullptr)
        {
            const double beatsPerSample = bpm / 60.0 / currentSampleRate;
            const double start = *ppq, end = start + numSamples * beatsPerSample;
            const auto& hits = playing->hits;
            for (auto i = playing->firstHitAtOrAfter (start); i < hits.size() && hits[i].beat < end; ++i)
            {
                const int offset = juce::jlimit (0, numSamples - 1, (int) ((hits[i].beat - start) / beatsPerSample));
                const auto vel = (juce::uint8) juce::jlimit (1, 127, juce::roundToInt (hits[i].velocity * 127.0f));
                if (hits[i].piece == kit::HatClosed) // apertura del charles antes del golpe
                    midi.addEvent (juce::MidiMessage::controllerEvent (10, 4, juce::roundToInt (hits[i].openness * 127.0f)), offset);
                midi.addEvent (juce::MidiMessage::noteOn (10, kit::pieces[hits[i].piece].note, vel), offset);
            }
        }
    }

    // Nivel de cada grupo de piezas en la mezcla
    {
        using namespace kit;
        const auto gain = [] (std::atomic<float>* dB) { return juce::Decibels::decibelsToGain (dB->load()); };
        const float kickGain = gain (kickDb), snareGain = gain (snareDb), hihatGain = gain (hihatDb), tomsGain = gain (tomsDb), cymbalsGain = gain (cymbalsDb);
        sampler.setPieceLevel (Kick, kickGain);
        for (auto p : { Snare, SideStick })
            sampler.setPieceLevel (p, snareGain);
        for (auto p : { HatClosed, HatPedal, HatOpen })
            sampler.setPieceLevel (p, hihatGain);
        for (auto p : { TomHigh, TomMid, TomFloor })
            sampler.setPieceLevel (p, tomsGain);
        for (auto p : { Crash, Ride, RideBell })
            sampler.setPieceLevel (p, cymbalsGain);
    }

    // Render a trozos entre eventos para que cada golpe caiga en su muestra exacta.
    // También suena lo que entre por MIDI (tocar el kit a mano o desde un clip).
    int pos = 0;
    for (const auto meta : midi)
    {
        const int t = juce::jlimit (0, numSamples, meta.samplePosition);
        sampler.render (buffer, pos, t - pos);
        pos = t;
        const auto msg = meta.getMessage();
        if (msg.isNoteOn())
            sampler.noteOn (msg.getNoteNumber(), msg.getFloatVelocity());
        else if (msg.isController() && msg.getControllerNumber() == 4)
            sampler.setHatOpenness ((float) msg.getControllerValue() / 127.0f);
    }
    sampler.render (buffer, pos, numSamples - pos);
    midi.clear();

    // Bus: sala, compresión en paralelo y de bus, brillo, saturación
    bus.process (buffer, room->load(), compression->load(), brightnessDb->load());

    buffer.applyGain (juce::Decibels::decibelsToGain (volumeDb->load(), -36.0f));
}

// ---------------------------------------------------------------------------
void DrummerProcessor::analyseFile (const juce::File& file)
{
    const int num = host.numerator.load(), den = host.denominator.load();
    if (num != 4 || den != 4)
    {
        status = Status::Error;
        statusText = i18n::tr ("Only 4/4 for now: the song is in %1/%2", num, den);
        sendChangeMessage();
        return;
    }

    job.reset(); // cancela un análisis en curso
    ++analysisRun;
    audioFile = file;
    status = Status::Analysing;
    statusText = i18n::tr ("Analysing %1 at %2 BPM...", file.getFileName(), juce::String (host.bpm.load(), 1));
    sendChangeMessage();

    job = std::make_unique<AnalysisJob> (*this, file, host.bpm.load(), 4);
    job->startThread();
}

void DrummerProcessor::timerCallback()
{
    // Al parar Ableton, si ha entrado algo nuevo por el sidechain, se analiza
    const bool nowPlaying = host.playing.load();
    const bool stopped = wasPlaying && ! nowPlaying;
    wasPlaying = nowPlaying;
    if (nowPlaying && recorder.heardSignal() && status != Status::Analysing)
        sendChangeMessage(); // la interfaz muestra cuánto lleva escuchado
    if (stopped && listenEnabled.load() && hasNewMaterial())
        analyseListened();
}

bool DrummerProcessor::hasNewMaterial() const
{
    // Volver a escuchar lo ya analizado no cuenta: se perderían los cambios hechos a las secciones.
    // Cuenta un compás nuevo, o empezar de cero (otro tempo, o borrado).
    if (! recorder.heardSignal())
        return false;
    const double bar = 4.0 * 60.0 / juce::jmax (1.0, host.bpm.load());
    return recorder.generation() != analysedGeneration || recorder.recordedSeconds() > analysedSeconds + bar;
}

bool DrummerProcessor::isListening() const
{
    return listenEnabled.load() && host.playing.load() && hasNewMaterial();
}

void DrummerProcessor::setListenEnabled (bool on)
{
    if (on == listenEnabled.load())
        return;
    // Al reanudar, lo que pasara en la pausa (p. ej. la grabación borrada por otra frecuencia al
    // exportar) no cuenta como novedad: solo lo que se escuche a partir de ahora
    if (on)
    {
        analysedGeneration = recorder.generation();
        analysedSeconds = recorder.recordedSeconds();
    }
    listenEnabled = on;
    sendChangeMessage();
}

void DrummerProcessor::analyseListened()
{
    analysedGeneration = recorder.generation();
    analysedSeconds = recorder.recordedSeconds();
    auto take = recorder.copy();
    const double seconds = take.samples.getNumSamples() / juce::jmax (1.0, take.sampleRate);
    if (seconds < 4.0 * 4.0 * 60.0 / juce::jmax (1.0, take.bpm)) // menos de 4 compases: nada que analizar
        return;

    const int num = host.numerator.load(), den = host.denominator.load();
    if (num != 4 || den != 4)
    {
        status = Status::Error;
        statusText = i18n::tr ("Only 4/4 for now: the song is in %1/%2", num, den);
        sendChangeMessage();
        return;
    }

    job.reset();
    ++analysisRun;
    audioFile = juce::File();
    // Lo escuchado empieza en el compás 1 de Ableton
    if (auto* p = params.getParameter (id::startBar))
        p->setValueNotifyingHost (p->convertTo0to1 (1.0f));
    status = Status::Analysing;
    statusText = i18n::tr ("Analysing what it heard at %1 BPM...", juce::String (take.bpm, 1));
    sendChangeMessage();

    analysis::MonoAudio mono { std::move (take.samples), take.sampleRate };
    job = std::make_unique<AnalysisJob> (*this, std::move (mono), take.bpm, 4);
    job->startThread();
}

void DrummerProcessor::setAnalysis (SongAnalysis newAnalysis)
{
    // Al volver a analizar la misma canción (más compases), se mantienen los cambios por tramos y la
    // estructura que dio el músico (la última parte se alarga o se recorta)
    const bool sameSong = analysis.isValid() && std::abs (analysis.bpm - newAnalysis.bpm) < 0.01;
    if (sameSong && newAnalysis.edits.empty())
        for (auto& e : analysis.edits)
            if (e.toBeat <= newAnalysis.numBars * (double) newAnalysis.beatsPerBar)
                newAnalysis.edits.push_back (e);
    if (sameSong && newAnalysis.patterns.empty())
        newAnalysis.patterns = analysis.patterns; // van por tipo de sección: valen con cualquier estructura
    if (sameSong && analysis.structureFromMusician && ! newAnalysis.structureFromMusician)
    {
        std::vector<Section> kept;
        for (auto s : analysis.sections)
            if (s.firstBar < newAnalysis.numBars)
            {
                s.numBars = juce::jmin (s.numBars, newAnalysis.numBars - s.firstBar);
                kept.push_back (s);
            }
        if (! kept.empty())
        {
            kept.back().numBars = newAnalysis.numBars - kept.back().firstBar;
            for (auto& s : kept)
                s.energy = structure::sectionEnergy (newAnalysis, s.firstBar, s.numBars);
            newAnalysis.sections = std::move (kept);
            newAnalysis.structureFromMusician = true;
        }
    }
    analysis = std::move (newAnalysis);
    status = Status::Ready;
    statusText = i18n::tr ("%1 \xc2\xb7 %2 bars \xc2\xb7 %3 sections", analysis.fileName, analysis.numBars, (int) analysis.sections.size());
    regenerate (false);
}

void DrummerProcessor::setSectionFill (int section, bool on)
{
    if (juce::isPositiveAndBelow (section, (int) analysis.sections.size()))
    {
        analysis.sections[(size_t) section].fill = on;
        regenerate (false);
    }
}

void DrummerProcessor::setSectionCrash (int section, bool on)
{
    if (juce::isPositiveAndBelow (section, (int) analysis.sections.size()))
    {
        analysis.sections[(size_t) section].crash = on;
        regenerate (false);
    }
}

void DrummerProcessor::setSectionIntensity (int section, float offset)
{
    if (juce::isPositiveAndBelow (section, (int) analysis.sections.size()))
    {
        analysis.sections[(size_t) section].intensityOffset = juce::jlimit (-0.5f, 0.5f, offset);
        regenerate (false);
    }
}

generator::Params DrummerProcessor::currentParams() const
{
    generator::Params p;
    p.style = (groove::Style) juce::jlimit (0, groove::NumStyles - 1, (int) params.getRawParameterValue (id::style)->load());
    p.intensity = params.getRawParameterValue (id::intensity)->load();
    p.complexity = params.getRawParameterValue (id::complexity)->load();
    p.feelMs = params.getRawParameterValue (id::feel)->load();
    p.humanize = params.getRawParameterValue (id::humanize)->load();
    p.followAccents = params.getRawParameterValue (id::follow)->load();
    p.firstBar = (int) params.getRawParameterValue (id::startBar)->load() - 1;
    p.seed = seed;
    return p;
}

void DrummerProcessor::regenerate (bool newVariation)
{
    if (newVariation)
        seed = (uint32_t) juce::Random::getSystemRandom().nextInt (1 << 30) + 1;

    if (! analysis.isValid())
    {
        publish (nullptr);
        return;
    }
    publish (std::make_shared<const Performance> (generator::generate (analysis, library, currentParams())));
}

void DrummerProcessor::publish (std::shared_ptr<const Performance> perf)
{
    performance = perf;
    {
        const juce::SpinLock::ScopedLockType lock (playLock);
        std::swap (playing, perf);
    }
    perf.reset(); // la anterior se libera aquí, fuera del hilo de audio
    sendChangeMessage();
}

void DrummerProcessor::parameterChanged (const juce::String&, float)
{
    triggerAsyncUpdate(); // regenerar en el hilo de mensajes
}

void DrummerProcessor::handleAsyncUpdate()
{
    regenerate (false);
}

juce::File DrummerProcessor::exportMidi()
{
    if (performance == nullptr || performance->hits.empty())
        return {};

    auto name = audioFile.getFileNameWithoutExtension();
    if (name.isEmpty())
        name = "cancion";
    auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                    .getChildFile ("Ghost Drummer").getChildFile ("Bateria - " + name + ".mid");
    file.getParentDirectory().createDirectory();
    return midiexport::writeFile (*performance, file) ? file : juce::File();
}

// ---------------------------------------------------------------------------
void DrummerProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = params.copyState();
    juce::ValueTree song ("Song");
    song.setProperty ("audioFile", audioFile.getFullPathName(), nullptr);
    song.setProperty ("seed", (int) seed, nullptr);
    song.setProperty ("listen", listenEnabled.load(), nullptr);
    if (analysis.isValid())
    {
        juce::MemoryOutputStream out;
        analysis.write (out);
        song.setProperty ("analysis", out.getMemoryBlock().toBase64Encoding(), nullptr);
    }
    state.removeChild (state.getChildWithName ("Song"), nullptr);
    state.appendChild (song, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void DrummerProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (params.state.getType()))
        return;

    auto state = juce::ValueTree::fromXml (*xml);
    auto song = state.getChildWithName ("Song");
    state.removeChild (song, nullptr);
    params.replaceState (state);

    if (song.isValid())
    {
        audioFile = juce::File (song.getProperty ("audioFile").toString());
        seed = (uint32_t) (int) song.getProperty ("seed", 1);
        listenEnabled = (bool) song.getProperty ("listen", true);
        juce::MemoryBlock block;
        SongAnalysis restored;
        if (block.fromBase64Encoding (song.getProperty ("analysis").toString()))
        {
            juce::MemoryInputStream in (block, false);
            if (restored.read (in) && restored.isValid())
            {
                setAnalysis (std::move (restored));
                return;
            }
        }
    }
    regenerate (false);
}

juce::AudioProcessorEditor* DrummerProcessor::createEditor()
{
    return new DrummerEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DrummerProcessor();
}
