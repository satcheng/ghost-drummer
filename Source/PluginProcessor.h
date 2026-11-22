#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include "analysis/SongAnalysis.h"
#include "core/Performance.h"
#include "generator/Generator.h"
#include "groove/GrooveLibrary.h"
#include "licensing/License.h"
#include "sampler/DrumSampler.h"
#include "mix/DrumBus.h"
#include "agent/DrummerAgent.h"
#include <mutex>

class DrummerProcessor : public juce::AudioProcessor,
                         public juce::ChangeBroadcaster,   // avisa a la interfaz de cambios en canción o batería
                         private juce::AudioProcessorValueTreeState::Listener,
                         private juce::AsyncUpdater
{
public:
    DrummerProcessor();
    ~DrummerProcessor() override;

    // ---- AudioProcessor ----
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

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
    Status getStatus() const { return status; }
    juce::String getStatusText() const { return statusText; }
    juce::File getAudioFile() const { return audioFile; }

    const SongAnalysis& getAnalysis() const { return analysis; }
    std::shared_ptr<const Performance> getPerformance() const { return performance; }

    void setSectionFill (int section, bool on);
    void setSectionCrash (int section, bool on);
    void setSectionIntensity (int section, float offset); // -0.5..0.5 sobre la intensidad global
    void regenerate (bool newVariation);

    // Escribe el MIDI en un temporal y lo devuelve (fichero vacío si no hay batería o no hay licencia)
    juce::File exportMidi();

    licensing::LicenseState& getLicense() { return license; }

    // Estado del transporte de Ableton (lo escribe el hilo de audio)
    struct HostInfo
    {
        std::atomic<double> bpm { 120.0 };
        std::atomic<double> ppq { 0.0 };
        std::atomic<bool> playing { false };
        std::atomic<bool> known { false };
        std::atomic<int> numerator { 4 }, denominator { 4 };
    } host;

    juce::StringArray missingSamples;

    // Pico reciente de lo que entra por el sidechain (0 si no llega nada o está desactivado)
    std::atomic<float> sidechainLevel { 0.0f };

    // ---- El batería con el que se habla (todo desde el hilo de mensajes) ----
    struct ChatLine
    {
        bool fromDrummer;
        juce::String text;
    };
    const std::vector<ChatLine>& getChat() const { return chat; }
    bool isDrummerThinking() const { return drummerThinking; }
    void askDrummer (const juce::String& text);
    bool canTalkToDrummer() const { return license.isLicensed(); } // la licencia es la credencial
    juce::String getDrummerBalance() const { return drummerBalance; } // «4,37 €»; vacío si aún no se sabe
    bool drummerNeedsCredit() const { return drummerErrorCode == "insufficient_credit"; }
    void openCreditsPage();                                            // recargar saldo en el navegador

private:
    void parameterChanged (const juce::String& id, float value) override;
    void handleAsyncUpdate() override;
    generator::Params currentParams() const;
    void setAnalysis (SongAnalysis newAnalysis);
    void publish (std::shared_ptr<const Performance> perf);

    // Lo que hace el agente, en el hilo de mensajes. Devuelven "" o el error para el agente.
    juce::var describeSongForAgent() const;
    juce::String setStyleForAgent (const juce::String& style);
    juce::String setParameterForAgent (const juce::String& name, double value);
    juce::String setSectionForAgent (int section, const juce::String& setting, double value);

    class AnalysisJob;
    std::unique_ptr<AnalysisJob> job;
    int analysisRun = 0; // descarta resultados de análisis cancelados
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);

    DrumSampler sampler;
    groove::Library library;
    licensing::LicenseState license;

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

    // Bus de batería: compresión suave y sala corta, como en una mezcla real
    DrumBus bus;
    double demoSecondsPlayed = 0.0;

    // El agente trabaja en su propio hilo, unido al plugin por un puente que se corta al cerrarlo
    // (cerrar el plugin nunca espera a una llamada en curso)
    struct AgentLink;
    std::shared_ptr<AgentLink> agentLink;
    std::vector<ChatLine> chat;
    bool drummerThinking = false;
    juce::String drummerBalance, drummerErrorCode;
    double currentSampleRate = 44100.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DrummerProcessor)
};
