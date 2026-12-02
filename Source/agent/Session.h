#pragma once
#include "DrummerAgent.h"
#include <vector>

// La conversación con el batería tal como la ve el plugin: las líneas del chat, si está pensando,
// la clave de la API y lo que lleva gastado. Todo se usa desde el hilo de mensajes; la llamada a
// Claude va en el hilo del Worker y su respuesta vuelve por el hilo de mensajes.
namespace agent
{
class Session
{
public:
    struct Line
    {
        bool fromDrummer;
        juce::String text;
    };

    // controls: normalmente un control::Bridge, porque las herramientas se ejecutan desde el hilo
    // del batería. keyFile: dónde se guarda la clave en este ordenador.
    Session (Controls& controls, Transport transport, juce::File keyFile, juce::String baseUrl);
    ~Session();

    void ask (const juce::String& text);
    void newConversation();

    const std::vector<Line>& lines() const { return chat; }
    bool isThinking() const { return thinking; }
    Usage usage() const { return spent; }

    bool hasKey() const { return key.isNotEmpty(); }
    void setKey (const juce::String& newKey); // vacía: la borra

    std::function<void()> onChange; // tras cualquier cambio, en el hilo de mensajes

private:
    void changed();

    Conversation conversation;
    std::unique_ptr<Worker> worker;
    juce::File keyFile;
    juce::String key, baseUrl;
    std::vector<Line> chat;
    bool thinking = false;
    Usage spent;

    // Las respuestas que llegan después de destruir la sesión se descartan
    std::shared_ptr<Session*> self = std::make_shared<Session*> (this);

    JUCE_DECLARE_NON_COPYABLE (Session)
};
} // namespace agent
