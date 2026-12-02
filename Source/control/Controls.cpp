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

juce::var Bridge::describeSong()
{
    auto song = std::make_shared<juce::var>();
    const auto error = call ([song] (Controls& c) { *song = c.describeSong(); return juce::String(); });
    if (error.isNotEmpty())
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("error", error);
        return juce::var (o);
    }
    return *song;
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
