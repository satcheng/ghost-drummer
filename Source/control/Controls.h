#pragma once
#include <juce_events/juce_events.h>
#include <memory>
#include <mutex>

// Lo que un agente puede consultar y cambiar del batería, por MCP (ver Source/mcp/). Son los mismos
// ajustes que los parámetros del plugin, más los de cada sección.
namespace control
{
struct Controls
{
    virtual ~Controls() = default;

    // Tempo, secciones (índice, compases, papel, energía, fill, crash, intensidad) y ajustes globales
    virtual juce::var describeSong() = 0;

    // Devuelven "" si fue bien o el motivo del error, para quien lo pidió
    virtual juce::String setStyle (const juce::String& style) = 0;
    virtual juce::String setGlobal (const juce::String& name, double value) = 0;
    virtual juce::String setSection (int section, const juce::String& setting, double value) = 0;
    virtual juce::String newVariation() = 0; // mismos ajustes, otros grooves y fills

    // Cambio en un tramo (ver control/Position.h para las posiciones): {"done": texto} o {"error": texto}
    virtual juce::var editRange (const juce::String& action, const juce::String& from, const juce::String& to, double amount) = 0;
    virtual juce::String removeEdit (int id) = 0; // id de get_song; -1 los quita todos

    // Estructura que da el músico: lista de {"start": posición, "role": tipo}. {"done"} o {"error"}
    virtual juce::var setStructure (const juce::var& sections) = 0;
    virtual juce::String useDetectedStructure() = 0; // vuelve a la que detectó el análisis
    // Corrige una sola parte («el estribillo empieza en el 0:45»); to vacío: hasta donde acababa
    virtual juce::var setPart (const juce::String& role, const juce::String& from, const juce::String& to) = 0;

    // Patrón propio en vez del groove del estilo (ver groove/Pattern.h). part: "song" o un tipo de
    // sección; rows: {"kick": "x...", ...}. {"done"} o {"error"}
    virtual juce::var setPattern (const juce::String& part, const juce::var& rows) = 0;
    virtual juce::String removePattern (const juce::String& part) = 0; // part vacío: todos
};

// Para usar Controls desde otro hilo: cada llamada se ejecuta en el hilo de mensajes, como si el
// músico moviera el control, y espera el resultado. Al cerrar el plugin se desconecta: desde
// entonces las llamadas devuelven un error en vez de tocarlo, y las que esperaban dejan de esperar
// si su hilo tiene que salir.
class Bridge : public Controls, public std::enable_shared_from_this<Bridge>
{
public:
    explicit Bridge (Controls& controls) : target (&controls) {}

    // Desde el hilo de mensajes, antes de destruir el destino
    void disconnect();

    juce::var describeSong() override;
    juce::String setStyle (const juce::String& style) override;
    juce::String setGlobal (const juce::String& name, double value) override;
    juce::String setSection (int section, const juce::String& setting, double value) override;
    juce::String newVariation() override;
    juce::var editRange (const juce::String& action, const juce::String& from, const juce::String& to, double amount) override;
    juce::String removeEdit (int id) override;
    juce::var setStructure (const juce::var& sections) override;
    juce::String useDetectedStructure() override;
    juce::var setPart (const juce::String& role, const juce::String& from, const juce::String& to) override;
    juce::var setPattern (const juce::String& part, const juce::var& rows) override;
    juce::String removePattern (const juce::String& part) override;

    static constexpr int timeoutMs = 5000;

private:
    juce::var callForObject (std::function<juce::var (Controls&)> fn);
    juce::String call (std::function<juce::String (Controls&)> fn);

    std::mutex mutex;
    Controls* target;
};
} // namespace control
