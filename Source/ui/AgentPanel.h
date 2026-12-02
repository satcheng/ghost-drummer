#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

class DrummerProcessor;

// Panel lateral para hablar con el batería: conversación, campo de texto y, la primera vez,
// la clave de la API (que se guarda solo en este ordenador). Muestra lo que lleva gastado.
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
    void showKeyForm (bool show);

    DrummerProcessor& proc;
    juce::Label title, status, keyHelp;
    juce::TextEditor history, input, keyInput;
    juce::TextButton sendButton, keyButton, changeKeyButton, closeButton { "Cerrar" };
    bool editingKey = false;
    size_t shownLines = (size_t) -1;
};
