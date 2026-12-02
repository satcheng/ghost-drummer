#include "Session.h"
#include <juce_events/juce_events.h>
#if JUCE_MAC || JUCE_LINUX
 #include <sys/stat.h>
#endif

namespace agent
{
Session::Session (Controls& controls, Transport transport, juce::File file, juce::String url)
    : conversation (controls, std::move (transport)), keyFile (std::move (file)), baseUrl (std::move (url))
{
    worker = std::make_unique<Worker> (conversation);
    key = keyFile.loadFileAsString().trim();
}

Session::~Session()
{
    *self = nullptr;
    worker.reset(); // corta la petición en curso y espera a que el hilo termine
}

void Session::changed()
{
    if (onChange)
        onChange();
}

void Session::setKey (const juce::String& newKey)
{
    key = newKey.trim();
    if (key.isEmpty())
        keyFile.deleteFile();
    else
    {
        // Permisos 0600 antes de escribir: la clave nunca está en un fichero legible por otros
        keyFile.getParentDirectory().createDirectory();
        keyFile.create();
       #if JUCE_MAC || JUCE_LINUX
        ::chmod (keyFile.getFullPathName().toRawUTF8(), 0600);
       #endif
        juce::FileOutputStream out (keyFile);
        if (out.openedOk())
        {
            out.setPosition (0);
            out.truncate();
            out.writeText (key, false, false, nullptr);
        }
    }
    changed();
}

void Session::newConversation()
{
    if (thinking)
        return;
    conversation.clear();
    chat.clear();
    changed();
}

void Session::ask (const juce::String& message)
{
    const auto text = message.trim();
    if (thinking || text.isEmpty())
        return;
    chat.push_back ({ false, text });
    if (key.isEmpty())
    {
        chat.push_back ({ true, juce::String::fromUTF8 ("Para hablar conmigo hace falta una clave de la API de Anthropic.") });
        changed();
        return;
    }

    Config config;
    config.apiKey = key;
    config.baseUrl = baseUrl;
    thinking = worker->start (text, config, [weak = std::weak_ptr<Session*> (self)] (const juce::String& reply, const juce::String& error, Usage usage)
    {
        juce::MessageManager::callAsync ([weak, reply, error, usage]
        {
            auto alive = weak.lock();
            if (alive == nullptr || *alive == nullptr)
                return;
            auto& s = **alive;
            s.chat.push_back ({ true, error.isNotEmpty() ? error : reply });
            s.thinking = false;
            s.spent = usage;
            s.changed();
        });
    });
    if (! thinking)
        chat.push_back ({ true, juce::String::fromUTF8 ("Sigo con lo anterior: prueba en un momento.") });
    changed();
}
} // namespace agent
