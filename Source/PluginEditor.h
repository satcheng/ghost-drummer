#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "ui/SongView.h"
#include "ui/Theme.h"
#include "connect/AgentConfig.h"
#include "i18n/Strings.h"

// Interfaz solo informativa: qué está haciendo el batería, la canción que ha escuchado y la
// conexión con el agente. Todo lo que se cambia (estilo, intensidad, fills...) se pide desde una
// conversación con un agente por MCP. Lo único que se toca es el MIDI para arrastrar a Ableton,
// porque eso no lo puede hacer el agente.
class DrummerEditor : public juce::AudioProcessorEditor,
                      public juce::DragAndDropContainer,
                      private juce::ChangeListener,
                      private juce::Timer
{
public:
    explicit DrummerEditor (DrummerProcessor&);
    ~DrummerEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    // Botón que se arrastra a Ableton y suelta el .mid
    struct DragMidiButton : juce::Component
    {
        explicit DragMidiButton (DrummerEditor& e) : editor (e) { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
        void paint (juce::Graphics&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }
        DrummerEditor& editor;
        bool dragging = false;
    };

    // Botón para conectar un agente con el batería (ver showConnectMenu)
    struct CopyConnectButton : juce::Component
    {
        explicit CopyConnectButton (DrummerEditor& e) : editor (e) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }
        DrummerEditor& editor;
    };

    // Conectar un agente: menú con los instalados (se configuran solos) y, para los demás, una
    // petición en lenguaje natural con la ruta del puente, sin el comando de ningún proveedor
    static constexpr const char* mcpName = "ghost-drummer";
    static constexpr int copyItem = 1000;
    static juce::String bridgePath();
    void showConnectMenu();
    void copyConnectRequest();

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void refreshSong();
    void showMessage (const juce::String& text, int ticks);
    juce::String hostStatus() const;

    DrummerProcessor& proc;
    theme::LookAndFeel lnf;

    DragMidiButton dragButton { *this };
    CopyConnectButton copyButton { *this };
    juce::TextButton listenButton;
    void updateListenButton();
    juce::Label fileLabel, infoLabel;
    SongView songView;

    juce::String transientMessage, lastHostStatus;
    int transientTicks = 0;
    bool agentWasConnected = false;
    int agentNoteShown = 0;

    juce::Rectangle<int> songPanel, agentPanel, statusPill;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DrummerEditor)
};
