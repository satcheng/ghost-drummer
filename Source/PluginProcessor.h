#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include "analysis/SongAnalysis.h"
#include "core/Performance.h"
#include "generator/Generator.h"
#include "groove/GrooveLibrary.h"
#include "sampler/DrumSampler.h"
#include "mix/DrumBus.h"
#include "control/Controls.h"
#include "listen/TakeRecorder.h"
#include "mcp/LocalSocket.h"

// Identificadores de los parámetros del plugin (se guardan en el proyecto: no cambiarlos)
namespace paramid
{
inline const juce::String style = "style", intensity = "intensity", complexity = "complexity", feel = "feel",
                          humanize = "humanize", follow = "follow", startBar = "startBar", volume = "volume", room = "room",
                          kick = "kickLevel", snare = "snareLevel", hihat = "hihatLevel", toms = "tomsLevel",
                          cymbals = "cymbalsLevel", compression = "compression", brightness = "brightness";
}

class DrummerProcessor : public juce::AudioProcessor,
                         public juce::ChangeBroadcaster,   // avisa a la interfaz de cambios en canción o batería
                         public control::Controls,         // lo que pueden cambiar el chat y el MCP
                         private juce::AudioProcessorValueTreeState::Listener,
                         private juce::AsyncUpdater,
                         private juce::Timer               // mira si Ableton ha parado para analizar lo escuchado
{
public:
    DrummerProcessor();
    ~DrummerProcessor() override;

    // ---- AudioProcessor ----
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    // VST3: la entrada es un sidechain (kAux), no la principal
    struct SidechainOnly : juce::VST3ClientExtensions
    {
        bool getPluginHasMainInput() const override { return false; }
    } vst3Extensions;
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return &vst3Extensions; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- Para la interfaz (hilo de mensajes) ----
    enum class Status { Empty, Analysing, Ready, Error };

    juce::AudioProcessorValueTreeState params;

    void analyseFile (const juce::File& file);

    // Lo que entra por el sidechain mientras suena Ableton. Al parar se analiza solo.
    const TakeRecorder& getRecorder() const { return recorder; }

    // Conexión con el agente por MCP
    bool isMcpListening() const { return mcpServer != nullptr && mcpServer->isListening(); }
    bool isAgentConnected() const { return mcpServer != nullptr && mcpServer->isConnected(); }
    bool isListening() const;   // sonando y con algo nuevo sin analizar
    void analyseListened();     // analiza ya lo escuchado (sin esperar a que pare)
    // Escucha en pausa: no graba el sidechain ni vuelve a analizar, así la batería no cambia al
    // exportar o grabarla en otra pista. Se guarda con el proyecto.
    bool isListenEnabled() const { return listenEnabled.load(); }
    void setListenEnabled (bool on);
    Status getStatus() const { return status; }
    juce::String getStatusText() const { return statusText; }
    juce::File getAudioFile() const { return audioFile; }

    const SongAnalysis& getAnalysis() const { return analysis; }
    std::shared_ptr<const Performance> getPerformance() const { return performance; }

    void setSectionFill (int section, bool on);
    void setSectionCrash (int section, bool on);
    void setSectionIntensity (int section, float offset); // -0.5..0.5 sobre la intensidad global
    void regenerate (bool newVariation);

    // Escribe el MIDI en un temporal y lo devuelve (fichero vacío si no hay batería)
    juce::File exportMidi();


    // Estado del transporte de Ableton (lo escribe el hilo de audio)
    struct HostInfo
    {
        std::atomic<double> bpm { 120.0 };
        std::atomic<double> ppq { 0.0 };
        std::atomic<bool> playing { false };
        std::atomic<bool> known { false };
        std::atomic<int> numerator { 4 }, denominator { 4 };
    } host;

    // Lo que llega por el sidechain (lo escribe el hilo de audio): canales y pico desde la última lectura
    struct SidechainInfo
    {
        std::atomic<int> channels { 0 };
        std::atomic<float> peak { 0.0f };
    } sidechain;

    juce::StringArray missingSamples;

    // ---- control::Controls (hilo de mensajes; desde otro hilo, a través de un control::Bridge) ----
    juce::var describeSong() override;
    juce::String setStyle (const juce::String& style) override;
    juce::String setGlobal (const juce::String& name, double value) override;
    juce::String setSection (int section, const juce::String& setting, double value) override;
    juce::String newVariation() override;
    juce::var editRange (const juce::String& action, const juce::String& from, const juce::String& to, double amount) override;
    juce::String removeEdit (int id) override;
    juce::var setStructure (const juce::var& sections) override;
    juce::String useDetectedStructure() override;
    juce::var setPart (const juce::String& role, const juce::String& from, const juce::String& to) override;
    juce::var setPattern (const juce::String& part, const juce::var& rows) override;
    juce::String removePattern (const juce::String& part) override;
    static juce::String patternPartName (int part); // como lo escribe el agente: song, verse...

    // Lo último que cambió el agente, para la interfaz: texto ya traducido y tramo en compases de la
    // toma (-1 si no es un tramo). serial cambia con cada cambio.
    struct AgentNote
    {
        juce::String text;
        double fromBar = -1.0, toBar = -1.0;
        int serial = 0;
    };
    const AgentNote& getAgentNote() const { return agentNote; }


private:
    void parameterChanged (const juce::String& id, float value) override;
    void handleAsyncUpdate() override;
    void timerCallback() override;
    generator::Params currentParams() const;
    void setAnalysis (SongAnalysis newAnalysis);
    void publish (std::shared_ptr<const Performance> perf);

    class AnalysisJob;
    std::unique_ptr<AnalysisJob> job;
    int analysisRun = 0; // descarta resultados de análisis cancelados
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);

    DrumSampler sampler;
    groove::Library library;

    SongAnalysis analysis;
    std::shared_ptr<const Performance> performance;
    juce::File audioFile;
    uint32_t seed = 1;
    Status status = Status::Empty;
    juce::String statusText;

    // Lo que suena: el hilo de audio lo lee con tryLock, el de mensajes lo cambia
    juce::SpinLock playLock;
    std::shared_ptr<const Performance> playing;

    std::atomic<float>* volumeDb = nullptr;
    std::atomic<float>* room = nullptr;
    // Mezcla: nivel de cada grupo de piezas (dB), compresión en paralelo (0..1) y brillo (dB)
    std::atomic<float>* kickDb = nullptr, * snareDb = nullptr, * hihatDb = nullptr, * tomsDb = nullptr, * cymbalsDb = nullptr;
    std::atomic<float>* compression = nullptr, * brightnessDb = nullptr;

    // Bus de batería: compresión suave y sala corta, como en una mezcla real
    DrumBus bus;

    // El agente llega por MCP (Source/mcp/): su hilo llama a los controles por un puente que se corta
    // al cerrar el plugin
    std::shared_ptr<control::Bridge> bridge;
    std::unique_ptr<mcp::Server> mcpServer;
    double currentSampleRate = 44100.0;

    TakeRecorder recorder;
    int analysedGeneration = -1;  // lo último analizado: generación y duración de la grabación
    double analysedSeconds = 0.0;
    bool hasNewMaterial() const;
    bool wasPlaying = false;
    std::atomic<bool> listenEnabled { true }; // lo lee el hilo de audio

    AgentNote agentNote;
    void noteAgent (const juce::String& text, double fromBar = -1.0, double toBar = -1.0);
    juce::String sectionName (int section) const; // «compases 15-16», para la interfaz
    juce::String describeSections() const;        // para el agente: «Verse 5-9 (0:09.1), ...»

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DrummerProcessor)
};
