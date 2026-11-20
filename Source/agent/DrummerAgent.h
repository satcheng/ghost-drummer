#pragma once
#include <juce_core/juce_core.h>
#include <functional>

// El batería con el que se habla. El plugin manda la conversación al servicio de deGuevara
// (repo deguevara-drummer-api) con la licencia del músico; el servicio cobra del saldo
// prepago y llama a Claude. Las instrucciones y las herramientas del batería viven en el
// servicio; aquí se ejecutan las herramientas (cambian los controles del plugin).
//
// - La conversación solo crece: cada respuesta se guarda entera (con su razonamiento) y nunca
//   se edita lo ya enviado.
// - send() bloquea mientras dura la llamada: se usa desde un hilo propio, nunca el de audio ni
//   el de mensajes.
namespace agent
{
// Lo que el batería puede consultar y cambiar del plugin. Devuelven "" si fue bien o el error.
struct Controls
{
    virtual ~Controls() = default;
    virtual juce::var describeSong() = 0;
    virtual juce::String setStyle (const juce::String& style) = 0;
    virtual juce::String setParameter (const juce::String& name, double value) = 0;
    virtual juce::String setSection (int section, const juce::String& setting, double value) = 0;
};

struct Config
{
    juce::String license;   // credencial del músico
    juce::String baseUrl;   // servicio de deGuevara
    juce::String pluginVersion;
};

// Envía una petición HTTP POST con cuerpo JSON y devuelve la respuesta ya parseada.
// Si no hay respuesta (sin red, timeout), devuelve var() y rellena error.
using Transport = std::function<juce::var (const juce::String& url, const juce::StringPairArray& headers,
                                           const juce::String& body, int& httpStatus, juce::String& error)>;
Transport httpTransport();

class Conversation
{
public:
    Conversation (Controls& controls, Transport transport);

    // Envía un mensaje del músico, ejecuta las herramientas que pida el batería y devuelve su
    // respuesta final. Si falla, devuelve "" y deja el motivo en error y su código en errorCode
    // (p. ej. "insufficient_credit"); la conversación queda como estaba antes del mensaje.
    juce::String send (const juce::String& text, const Config& config, juce::String& error, juce::String& errorCode);

    const juce::Array<juce::var>& history() const { return messages; }
    void clear() { messages.clear(); }

    // Saldo que devolvió el servicio en la última respuesta («4,37 €»; vacío si aún no se sabe)
    juce::String balance() const { return lastBalance; }

    // Piezas expuestas para los tests
    static juce::StringPairArray headers (const Config& config);

private:
    juce::var runTool (const juce::var& toolUse);

    Controls& controls;
    Transport transport;
    juce::Array<juce::var> messages;
    juce::String lastBalance;
};
} // namespace agent
