#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "analysis/AudioAnalyzer.h"
#include "analysis/Structure.h"
#include "export/MidiExport.h"
#include <BinaryData.h>
#include <map>
#include <mutex>
#include <thread>

namespace
{
namespace id
{
const juce::String style = "style", intensity = "intensity", complexity = "complexity", feel = "feel",
                   humanize = "humanize", follow = "follow", startBar = "startBar", volume = "volume", room = "room";
}

constexpr double maxAudioMinutes = 20.0;
constexpr double demoPlaySeconds = 60.0, demoMuteSeconds = 3.0; // modo demo: 3 s de silencio cada minuto

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    StringArray styles;
    for (auto* s : groove::styleNames)
        styles.add (s);

    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (juce::roundToInt (v * 100)) + " %"; });
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { id::style, 1 }, "Estilo", styles, 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { id::intensity, 1 }, "Intensidad", NormalisableRange<float> (0.0f, 1.0f), 0.5f, pct));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { id::complexity, 1 }, "Complejidad", NormalisableRange<float> (0.0f, 1.0f), 0.5f, pct));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { id::feel, 1 }, "Feel", NormalisableRange<float> (-30.0f, 30.0f), 0.0f,
                                                  AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction ([] (float v, int)
                                                  {
                                                      const int ms = juce::roundToInt (v);
                                                      return ms == 0 ? String ("En el tiempo") : ms > 0 ? juce::String::fromUTF8 ("Detrás +") + String (ms) + " ms" : "Delante " + String (ms) + " ms";
                                                  })));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { id::humanize, 1 }, "Humanize", NormalisableRange<float> (0.0f, 1.0f), 0.5f, pct));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { id::follow, 1 }, "Seguir acentos", NormalisableRange<float> (0.0f, 1.0f), 0.6f, pct));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { id::room, 1 }, "Sala", NormalisableRange<float> (0.0f, 1.0f), 0.35f, pct));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { id::startBar, 1 }, juce::String::fromUTF8 ("Compás inicial"), 1, 512, 1));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { id::volume, 1 }, "Volumen", NormalisableRange<float> (-36.0f, 6.0f), 0.0f,
                                                  AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int)
                                                  { return v <= -35.9f ? String ("Silencio") : String (v, 1) + " dB"; })));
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
} // namespace

// ---------------------------------------------------------------------------
// Análisis en segundo plano: lee el fichero, analiza y entrega el resultado
// al hilo de mensajes. Se puede cancelar (cargar otro fichero o cerrar).
class DrummerProcessor::AnalysisJob : public juce::Thread
{
public:
    AnalysisJob (DrummerProcessor& p, juce::File f, double songBpm, int songBeatsPerBar)
        : juce::Thread ("deGuevara analysis"), owner (p), alive (p.alive), run_ (p.analysisRun),
          file (std::move (f)), bpm (songBpm), beatsPerBar (songBeatsPerBar)
    {
    }

    ~AnalysisJob() override { stopThread (10000); }

    void run() override
    {
        SongAnalysis result;
        juce::String error;
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
            if (reader == nullptr)
                error = "No se puede leer " + file.getFileName() + " (usa WAV, AIFF, FLAC, MP3 u OGG)";
            else if (reader->lengthInSamples > (juce::int64) (maxAudioMinutes * 60.0 * reader->sampleRate))
                error = juce::String::fromUTF8 ("El audio dura más de ") + juce::String ((int) maxAudioMinutes) + " minutos";
            else
            {
                // Mezcla a mono mientras lee, por bloques, para no gastar memoria de más
                const int len = (int) reader->lengthInSamples;
                juce::AudioBuffer<float> mono (1, len), block ((int) juce::jmax (1u, reader->numChannels), 65536);
                mono.clear();
                for (int pos = 0; pos < len && ! threadShouldExit(); pos += block.getNumSamples())
                {
                    const int n = juce::jmin (block.getNumSamples(), len - pos);
                    reader->read (&block, 0, n, pos, true, true);
                    for (int ch = 0; ch < block.getNumChannels(); ++ch)
                        mono.addFrom (0, pos, block, ch, 0, n, 1.0f / (float) block.getNumChannels());
                }

                analysis::Options opt;
                opt.bpm = bpm;
                opt.beatsPerBar = beatsPerBar;
                opt.shouldCancel = [this] { return threadShouldExit(); };
                result = analysis::analyze (mono, reader->sampleRate, opt);
                if (! threadShouldExit())
                {
                    result.fileName = file.getFileName();
                    structure::detectSections (result);
                    if (! result.isValid())
                        error = "El audio es demasiado corto para analizarlo";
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
    double bpm;
    int beatsPerBar;
};

// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
// Puente entre el agente (en su hilo) y el plugin (en el de mensajes). Cada herramienta se
// ejecuta en el hilo de mensajes, como si el músico moviera el control; si el plugin ya se ha
// cerrado, devuelve un error en vez de esperar.
struct DrummerProcessor::AgentLink : agent::Controls, std::enable_shared_from_this<AgentLink>
{
    std::mutex mutex;
    DrummerProcessor* owner = nullptr;
    std::unique_ptr<agent::Conversation> conversation;

    template <typename Fn>
    juce::String onMessageThread (Fn&& fn)
    {
        auto self = shared_from_this();
        auto done = std::make_shared<juce::WaitableEvent>();
        auto result = std::make_shared<juce::String>();
        juce::MessageManager::callAsync ([self, done, result, fn]
        {
            {
                std::lock_guard<std::mutex> lock (self->mutex);
                *result = self->owner != nullptr ? fn (*self->owner) : juce::String::fromUTF8 ("El plugin se ha cerrado.");
            }
            done->signal();
        });
        return done->wait (5000) ? *result : juce::String::fromUTF8 ("El plugin no responde.");
    }

    juce::var describeSong() override
    {
        auto song = std::make_shared<juce::var>();
        onMessageThread ([song] (DrummerProcessor& p) { *song = p.describeSongForAgent(); return juce::String(); });
        return *song;
    }
    juce::String setStyle (const juce::String& style) override
    {
        return onMessageThread ([style] (DrummerProcessor& p) { return p.setStyleForAgent (style); });
    }
    juce::String setParameter (const juce::String& name, double value) override
    {
        return onMessageThread ([name, value] (DrummerProcessor& p) { return p.setParameterForAgent (name, value); });
    }
    juce::String setSection (int section, const juce::String& setting, double value) override
    {
        return onMessageThread ([section, setting, value] (DrummerProcessor& p) { return p.setSectionForAgent (section, setting, value); });
    }
};

DrummerProcessor::DrummerProcessor()
    // Entrada de sidechain opcional (desactivada por defecto): lo que el músico le manda desde
    // Ableton (guitarra, grupo o master) para que el plugin escuche la canción sin exportarla
    : AudioProcessor (BusesProperties()
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      params (*this, nullptr, "deGuevaraDrummer", createLayout())
{
    for (auto* p : { &id::style, &id::intensity, &id::complexity, &id::feel, &id::humanize, &id::follow, &id::startBar })
        params.addParameterListener (*p, this);
    volumeDb = params.getRawParameterValue (id::volume);
    room = params.getRawParameterValue (id::room);

    agentLink = std::make_shared<AgentLink>();
    agentLink->owner = this;
    agentLink->conversation = std::make_unique<agent::Conversation> (*agentLink, agent::httpTransport());

    missingSamples = sampler.loadKit (embeddedSample);
    jassert (missingSamples.isEmpty());

    juce::MemoryInputStream grooves (BinaryData::grooves_bin, (size_t) BinaryData::grooves_binSize, false);
    library.read (grooves);
}

DrummerProcessor::~DrummerProcessor()
{
    {
        // Corta el puente: una llamada del agente en curso termina sin tocar el plugin
        std::lock_guard<std::mutex> lock (agentLink->mutex);
        agentLink->owner = nullptr;
    }
    *alive = false;
    alive.reset();
    job.reset();
    cancelPendingUpdate();
}

void DrummerProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    sampler.prepare (sampleRate);

    bus.prepare (sampleRate, samplesPerBlock);
}

bool DrummerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in = layouts.getMainInputChannelSet();
    const bool inputOk = in.isDisabled() || in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono();
    return inputOk && (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono());
}

void DrummerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    // Sidechain: comparte canales con la salida, así que se lee antes de limpiar el búfer
    {
        float peak = 0.0f;
        if (getBus (true, 0) != nullptr && getBus (true, 0)->isEnabled())
        {
            const auto in = getBusBuffer (buffer, true, 0);
            for (int ch = 0; ch < in.getNumChannels(); ++ch)
                peak = juce::jmax (peak, in.getMagnitude (ch, 0, in.getNumSamples()));
        }
        // Nivel con caída lenta para el indicador de la interfaz
        sidechainLevel.store (juce::jmax (peak, sidechainLevel.load() * 0.9f));
    }
    buffer.clear();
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

    // Modo demo: silencios periódicos mientras suena la batería generada
    bool demoMute = false;
    if (isPlaying && ! license.isLicensed())
    {
        demoSecondsPlayed += numSamples / currentSampleRate;
        demoMute = std::fmod (demoSecondsPlayed, demoPlaySeconds + demoMuteSeconds) > demoPlaySeconds;
    }

    // Golpes de la interpretación que caen en este bloque
    if (isPlaying && ppq && ! demoMute)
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
                midi.addEvent (juce::MidiMessage::noteOn (10, kit::pieces[hits[i].piece].note, vel), offset);
            }
        }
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
    }
    sampler.render (buffer, pos, numSamples - pos);
    midi.clear();

    // Bus: sala, compresión en paralelo y de bus, saturación
    bus.process (buffer, room->load());

    buffer.applyGain (juce::Decibels::decibelsToGain (volumeDb->load(), -36.0f));
}

// ---------------------------------------------------------------------------
void DrummerProcessor::analyseFile (const juce::File& file)
{
    const int num = host.numerator.load(), den = host.denominator.load();
    if (num != 4 || den != 4)
    {
        status = Status::Error;
        statusText = juce::String::fromUTF8 ("De momento solo 4/4: la canción está en ") + juce::String (num) + "/" + juce::String (den);
        sendChangeMessage();
        return;
    }

    job.reset(); // cancela un análisis en curso
    ++analysisRun;
    audioFile = file;
    status = Status::Analysing;
    statusText = "Analizando " + file.getFileName() + " a " + juce::String (host.bpm.load(), 1) + " BPM...";
    sendChangeMessage();

    job = std::make_unique<AnalysisJob> (*this, file, host.bpm.load(), 4);
    job->startThread();
}

void DrummerProcessor::setAnalysis (SongAnalysis newAnalysis)
{
    analysis = std::move (newAnalysis);
    status = Status::Ready;
    statusText = analysis.fileName + juce::String::fromUTF8 (" · ") + juce::String (analysis.numBars) + juce::String::fromUTF8 (" compases · ")
               + juce::String (analysis.sections.size()) + " secciones";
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

// ---------------------------------------------------------------------------
// El batería con el que se habla
void DrummerProcessor::openCreditsPage()
{
    // La licencia va tras "#": el navegador no la manda al servidor ni queda en sus logs
    juce::URL (juce::String (DG_AGENT_URL).trimCharactersAtEnd ("/") + "/saldo#" + juce::URL::addEscapeChars (license.key(), true))
        .launchInDefaultBrowser();
}

void DrummerProcessor::askDrummer (const juce::String& message)
{
    const auto text = message.trim();
    if (drummerThinking || text.isEmpty())
        return;
    chat.push_back ({ false, text });
    if (! license.isLicensed())
    {
        chat.push_back ({ true, juce::String::fromUTF8 ("Para hablar conmigo hace falta activar tu licencia.") });
        sendChangeMessage();
        return;
    }
    drummerThinking = true;
    drummerErrorCode = {};
    sendChangeMessage();

    agent::Config config;
    config.license = license.key();
    config.baseUrl = DG_AGENT_URL;
    config.pluginVersion = JucePlugin_VersionString;
    std::thread ([link = agentLink, config, text]
    {
        juce::String error, code;
        const auto reply = link->conversation->send (text, config, error, code);
        const auto balance = link->conversation->balance();
        juce::MessageManager::callAsync ([link, reply, error, code, balance]
        {
            std::lock_guard<std::mutex> lock (link->mutex);
            if (auto* p = link->owner)
            {
                p->chat.push_back ({ true, error.isNotEmpty() ? error : reply });
                p->drummerThinking = false;
                p->drummerErrorCode = code;
                if (balance.isNotEmpty())
                    p->drummerBalance = balance;
                p->sendChangeMessage();
            }
        });
    }).detach();
}

juce::var DrummerProcessor::describeSongForAgent() const
{
    auto* song = new juce::DynamicObject();
    song->setProperty ("tempo_bpm", analysis.bpm);
    song->setProperty ("compases", analysis.numBars);
    song->setProperty ("toma", analysis.fileName);
    song->setProperty ("desfase_de_la_toma_ms", analysis.timingOffsetMs);

    const auto p = currentParams();
    auto* globals = new juce::DynamicObject();
    globals->setProperty ("style", groove::styleNames[(size_t) p.style]);
    globals->setProperty ("intensity", p.intensity);
    globals->setProperty ("complexity", p.complexity);
    globals->setProperty ("feel", p.feelMs);
    globals->setProperty ("humanize", p.humanize);
    globals->setProperty ("follow", p.followAccents);
    globals->setProperty ("room", room->load());
    globals->setProperty ("volume", volumeDb->load());
    song->setProperty ("ajustes", juce::var (globals));

    juce::Array<juce::var> sections;
    for (size_t i = 0; i < analysis.sections.size(); ++i)
    {
        const auto& s = analysis.sections[i];
        auto* o = new juce::DynamicObject();
        o->setProperty ("indice", (int) i);
        o->setProperty ("compases", juce::String (s.firstBar + 1) + "-" + juce::String (s.firstBar + s.numBars));
        o->setProperty ("papel", roleName (s.role));
        o->setProperty ("letra", analysis.letterFor (s));
        o->setProperty ("energia", juce::roundToInt (s.energy * 100.0f));
        o->setProperty ("fill", s.fill);
        o->setProperty ("crash", s.crash);
        o->setProperty ("intensity", s.intensityOffset);
        sections.add (juce::var (o));
    }
    song->setProperty ("secciones", sections);
    if (analysis.sections.empty())
        song->setProperty ("aviso", juce::String::fromUTF8 ("Todavía no hay toma analizada: el músico tiene que cargar un audio y pulsar Analizar."));
    return juce::var (song);
}

juce::String DrummerProcessor::setStyleForAgent (const juce::String& style)
{
    for (int i = 0; i < groove::NumStyles; ++i)
        if (style.equalsIgnoreCase (groove::styleNames[(size_t) i]))
        {
            auto* p = params.getParameter (id::style);
            p->setValueNotifyingHost (p->convertTo0to1 ((float) i));
            return {};
        }
    return "Estilo desconocido: " + style;
}

juce::String DrummerProcessor::setParameterForAgent (const juce::String& name, double value)
{
    static const std::map<juce::String, juce::String> ids {
        { "intensity", id::intensity }, { "complexity", id::complexity }, { "feel", id::feel }, { "humanize", id::humanize },
        { "follow", id::follow }, { "room", id::room }, { "volume", id::volume } };
    auto it = ids.find (name);
    if (it == ids.end())
        return juce::String::fromUTF8 ("Parámetro desconocido: ") + name;
    auto* p = dynamic_cast<juce::RangedAudioParameter*> (params.getParameter (it->second));
    const auto range = p->getNormalisableRange();
    p->setValueNotifyingHost (p->convertTo0to1 (juce::jlimit (range.start, range.end, (float) value)));
    return {};
}

juce::String DrummerProcessor::setSectionForAgent (int section, const juce::String& setting, double value)
{
    if (! juce::isPositiveAndBelow (section, (int) analysis.sections.size()))
        return juce::String::fromUTF8 ("No existe la sección ") + juce::String (section) + juce::String::fromUTF8 (" (hay ")
               + juce::String ((int) analysis.sections.size()) + ")";
    if (setting == "fill")
        setSectionFill (section, value > 0.5);
    else if (setting == "crash")
        setSectionCrash (section, value > 0.5);
    else if (setting == "intensity")
        setSectionIntensity (section, (float) value);
    else
        return "Ajuste desconocido: " + setting;
    return {};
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
    if (performance == nullptr || performance->hits.empty() || ! license.isLicensed())
        return {};

    auto name = audioFile.getFileNameWithoutExtension();
    if (name.isEmpty())
        name = "cancion";
    auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                    .getChildFile ("deGuevara Drummer").getChildFile ("Bateria - " + name + ".mid");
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
