#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "ui/SongView.h"
#include "ui/Theme.h"
#include "ui/AgentPanel.h"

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

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    // Knob con nombre y valor debajo
    struct Knob : juce::Component
    {
        Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& name);
        void resized() override;
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
        juce::Label name, value;
        juce::AudioProcessorValueTreeState::SliderAttachment attachment;
    };

    // Interruptor redondo (fill, crash)
    struct Switch : juce::ToggleButton
    {
        void paintButton (juce::Graphics&, bool, bool) override;
    };

    // Botón que se arrastra a Ableton y suelta el .mid
    struct DragMidiButton : juce::Component
    {
        explicit DragMidiButton (DrummerEditor& e) : editor (e) { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
        void paint (juce::Graphics&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        DrummerEditor& editor;
        bool dragging = false;
    };

    // Ventana para activar la licencia
    struct LicensePanel : juce::Component
    {
        explicit LicensePanel (DrummerEditor& e);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        DrummerEditor& editor;
        juce::TextEditor key;
        juce::TextButton activate { "Activar" }, close { "Cerrar" }, buy { "Comprar licencia" };
        juce::Label message;
    };

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void refreshSong();
    void refreshSection();
    void refreshLicense();
    void chooseFile();
    void showLicense (bool show);
    juce::String hostStatus() const;

    DrummerProcessor& proc;
    theme::LookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 500 };

    juce::TextButton loadButton { "Cargar audio" }, analyseButton { "Analizar" }, licenseButton, variationButton { juce::String::fromUTF8 ("Otra variación") };
    juce::TextButton agentButton { juce::String::fromUTF8 ("Hablar con el batería") };
    DragMidiButton dragButton { *this };
    juce::Label fileLabel, infoLabel, startBarLabel;
    juce::Slider startBar { juce::Slider::IncDecButtons, juce::Slider::TextBoxLeft };
    juce::AudioProcessorValueTreeState::SliderAttachment startBarAttachment;
    SongView songView;

    juce::OwnedArray<juce::TextButton> styleButtons;
    std::unique_ptr<juce::ParameterAttachment> styleAttachment;
    juce::OwnedArray<Knob> knobs;

    int selectedSection = 0;
    juce::Label sectionLetter, sectionName, sectionRange, grooveLabel, grooveValue, energyLabel, fillLabel, crashLabel;
    Switch fillSwitch, crashSwitch;
    float sectionEnergy = 0.0f;

    std::unique_ptr<LicensePanel> licensePanel;
    AgentPanel agentPanel { proc };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String transientMessage, lastHostStatus;
    int transientTicks = 0;

    juce::Rectangle<int> songPanel, stylePanel, sectionPanel, statusPill, energyBar;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DrummerEditor)
};
