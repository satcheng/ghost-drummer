#include "Controls.h"

namespace control
{
void Bridge::disconnect()
{
    std::lock_guard<std::mutex> lock (mutex);
    target = nullptr;
}

juce::String Bridge::call (std::function<juce::String (Controls&)> fn)
{
    auto self = shared_from_this();
    auto done = std::make_shared<juce::WaitableEvent>();
    auto result = std::make_shared<juce::String>();
    juce::MessageManager::callAsync ([self, done, result, run = std::move (fn)]
    {
        {
            std::lock_guard<std::mutex> lock (self->mutex);
            *result = self->target != nullptr ? run (*self->target) : juce::String ("The plugin has been closed.");
        }
        done->signal();
    });

    // Espera a trozos para salir enseguida si el hilo que llama tiene que terminar
    for (int waited = 0; waited < timeoutMs; waited += 50)
    {
        if (done->wait (50))
            return *result;
        if (juce::Thread::currentThreadShouldExit())
            return "The plugin has been closed.";
    }
    return "The plugin is not responding.";
}

juce::var Bridge::callForObject (std::function<juce::var (Controls&)> fn)
{
    auto out = std::make_shared<juce::var>();
    const auto error = call ([out, run = std::move (fn)] (Controls& c) { *out = run (c); return juce::String(); });
    if (error.isNotEmpty())
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("error", error);
        return juce::var (o);
    }
    return *out;
}

juce::var Bridge::describeSong()
{
    return callForObject ([] (Controls& c) { return c.describeSong(); });
}

juce::var Bridge::editRange (const juce::String& action, const juce::String& from, const juce::String& to, double amount)
{
    return callForObject ([action, from, to, amount] (Controls& c) { return c.editRange (action, from, to, amount); });
}

juce::var Bridge::setStructure (const juce::var& sections)
{
    // Copia propia: el var del hilo del MCP no se comparte con el de mensajes
    const auto copy = juce::JSON::parse (juce::JSON::toString (sections, true));
    return callForObject ([copy] (Controls& c) { return c.setStructure (copy); });
}

juce::var Bridge::setPart (const juce::String& role, const juce::String& from, const juce::String& to)
{
    return callForObject ([role, from, to] (Controls& c) { return c.setPart (role, from, to); });
}

juce::var Bridge::setPattern (const juce::String& part, const juce::var& rows)
{
    const auto copy = juce::JSON::parse (juce::JSON::toString (rows, true)); // como en setStructure
    return callForObject ([part, copy] (Controls& c) { return c.setPattern (part, copy); });
}

juce::String Bridge::removePattern (const juce::String& part)
{
    return call ([part] (Controls& c) { return c.removePattern (part); });
}

juce::String Bridge::useDetectedStructure()
{
    return call ([] (Controls& c) { return c.useDetectedStructure(); });
}

juce::String Bridge::removeEdit (int id)
{
    return call ([id] (Controls& c) { return c.removeEdit (id); });
}

juce::String Bridge::setStyle (const juce::String& style)
{
    return call ([style] (Controls& c) { return c.setStyle (style); });
}

juce::String Bridge::setGlobal (const juce::String& name, double value)
{
    return call ([name, value] (Controls& c) { return c.setGlobal (name, value); });
}

juce::String Bridge::setSection (int section, const juce::String& setting, double value)
{
    return call ([section, setting, value] (Controls& c) { return c.setSection (section, setting, value); });
}
juce::String Bridge::newVariation()
{
    return call ([] (Controls& c) { return c.newVariation(); });
}
} // namespace control
