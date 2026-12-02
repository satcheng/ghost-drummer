#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "ui/SongView.h"
#include "ui/Theme.h"
#include "i18n/Strings.h"

// Interfaz mínima: qué está haciendo el batería, la canción que ha escuchado, el estilo y el MIDI
// para arrastrar a Ableton. Lo demás (intensidad, fills por sección...) se cambia desde un agente
// por MCP o con los parámetros del plugin en Ableton.
class DrummerEditor : public juce::AudioProcessorEditor,
                      public juce::FileDragAndDropTarget,
                      public juce::DragAndDropContainer,
                      private juce::ChangeListener,
                      private juce::Timer
{
public:
    explicit DrummerEditor (DrummerProcessor&);
    ~DrummerEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // Soltar un fichero de audio sigue funcionando, como alternativa al sidechain
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int, int) override;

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

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void refreshSong();
    void showMessage (const juce::String& text, int ticks);
    juce::String hostStatus() const;

    DrummerProcessor& proc;
    theme::LookAndFeel lnf;

    DragMidiButton dragButton { *this };
    juce::Label fileLabel, infoLabel;
    SongView songView;
    juce::OwnedArray<juce::TextButton> styleButtons;
    std::unique_ptr<juce::ParameterAttachment> styleAttachment;

    juce::String transientMessage, lastHostStatus;
    int transientTicks = 0;

    juce::Rectangle<int> songPanel, stylePanel, statusPill;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DrummerEditor)
};
