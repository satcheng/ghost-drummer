#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "i18n/Strings.h"

namespace agent { class Session; }

// Panel lateral para hablar con el batería: conversación, campo de texto y, la primera vez,
// la clave de la API (que se guarda solo en este ordenador). Muestra lo que lleva gastado y
// permite empezar una conversación nueva.
class AgentPanel : public juce::Component
{
public:
    explicit AgentPanel (agent::Session& session);

    void refresh(); // tras cualquier cambio en la sesión
    std::function<void()> onClose;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    void send();
    void showKeyForm (bool show);

    agent::Session& session;
    juce::Label title, status, keyHelp;
    juce::TextEditor history, input, keyInput;
    juce::TextButton sendButton, keyButton, changeKeyButton, newButton, closeButton { i18n::tr ("Close") };
    bool editingKey = false;
    size_t shownLines = (size_t) -1;
};
