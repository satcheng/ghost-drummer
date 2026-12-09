#include "control/Controls.h"

namespace
{
struct Target : control::Controls
{
    std::atomic<bool> onMessageThread { false };
    std::atomic<int> calls { 0 };
    juce::var describeSong() override { return juce::var ("cancion"); }
    juce::String setStyle (const juce::String&) override
    {
        ++calls;
        onMessageThread = juce::MessageManager::getInstance()->isThisTheMessageThread();
        return {};
    }
    juce::String setGlobal (const juce::String&, double) override { ++calls; return "fuera de rango"; }
    juce::String setSection (int, const juce::String&, double) override { ++calls; return {}; }
    juce::String newVariation() override { ++calls; return {}; }
    juce::var editRange (const juce::String&, const juce::String&, const juce::String&, double) override { ++calls; return {}; }
    juce::String removeEdit (int) override { ++calls; return {}; }
    juce::var setStructure (const juce::var&) override { ++calls; return {}; }
    juce::String useDetectedStructure() override { ++calls; return {}; }
    juce::var setPart (const juce::String&, const juce::String&, const juce::String&) override { ++calls; return {}; }
    juce::var setPattern (const juce::String&, const juce::var&) override { ++calls; return {}; }
    juce::String removePattern (const juce::String&) override { ++calls; return {}; }
};

// Ejecuta fn en otro hilo mientras este (el de mensajes) atiende las llamadas
template <typename Fn>
void fromAnotherThread (Fn fn)
{
    std::atomic<bool> done { false };
    juce::Thread::launch ([&] { fn(); done = true; });
    for (int i = 0; i < 200 && ! done; ++i)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
}
} // namespace

class ControlTests : public juce::UnitTest
{
public:
    ControlTests() : juce::UnitTest ("Controles", "GhostDrummer") {}

    void runTest() override
    {
        juce::MessageManager::getInstance()->setCurrentThreadAsMessageThread();

        beginTest ("El puente ejecuta cada llamada en el hilo de mensajes y devuelve su resultado");
        {
            Target target;
            auto bridge = std::make_shared<control::Bridge> (target);
            juce::String style, param;
            juce::var song;
            fromAnotherThread ([&] { style = bridge->setStyle ("Funk"); param = bridge->setGlobal ("intensity", 2.0); song = bridge->describeSong(); });
            expect (style.isEmpty());
            expectEquals (param, juce::String ("fuera de rango"));
            expectEquals (song.toString(), juce::String ("cancion"));
            expect (target.onMessageThread.load());
        }

        beginTest ("Desconectado, no toca el plugin y devuelve un error");
        {
            Target target;
            auto bridge = std::make_shared<control::Bridge> (target);
            bridge->disconnect();
            juce::String error;
            juce::var song;
            fromAnotherThread ([&] { error = bridge->setSection (0, "fill", 1.0); song = bridge->describeSong(); });
            expect (error.isNotEmpty());
            expect (song["error"].toString().isNotEmpty());
            expectEquals (target.calls.load(), 0);
        }
    }
};

static ControlTests controlTests;
