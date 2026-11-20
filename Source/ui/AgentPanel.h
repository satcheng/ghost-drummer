#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

class DrummerProcessor;

// Panel lateral para hablar con el batería: conversación, campo de texto, saldo y botón para
// recargarlo. La credencial es la licencia del plugin; sin licencia, explica que hace falta.
class AgentPanel : public juce::Component
{
public:
    explicit AgentPanel (DrummerProcessor& processor);

    void refresh(); // tras cualquier cambio en el procesador
    std::function<void()> onClose;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    void send();

    DrummerProcessor& proc;
    juce::Label title, status, noLicense;
    juce::TextEditor history, input;
    juce::TextButton sendButton, creditsButton, closeButton { "Cerrar" };
    size_t shownLines = (size_t) -1;
};
