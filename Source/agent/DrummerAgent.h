#pragma once
#include <juce_core/juce_core.h>
#include "control/Controls.h"
#include <functional>

// El batería con el que se habla: Claude (API de Anthropic) con herramientas que tocan lo mismo
// que la interfaz (estilo, intensidad, complejidad... y fill, crash e intensidad por sección).
//
// - Cada respuesta se guarda entera (con su razonamiento) y no se edita lo ya enviado. Solo se
//   recuerdan los últimos maxExchanges mensajes del músico, para que el coste no crezca sin fin.
// - send() bloquea mientras dura la llamada: se usa desde un hilo propio (Worker), nunca el de
//   audio ni el de mensajes.
// - La URL base se fija al compilar (DG_AGENT_URL); por defecto, la API de Anthropic con la clave
//   del usuario.
namespace agent
{
using Controls = control::Controls;

struct Config
{
    juce::String apiKey;
    juce::String baseUrl = "https://api.anthropic.com";
    juce::String model = "claude-opus-5-5";
};

// Envía una petición HTTP POST con cuerpo JSON y devuelve la respuesta ya parseada.
// Si no hay respuesta (sin red, timeout), devuelve var() y rellena error.
using Transport = std::function<juce::var (const juce::String& url, const juce::StringPairArray& headers,
                                           const juce::String& body, int& httpStatus, juce::String& error)>;
Transport httpTransport();

struct Usage
{
    juce::int64 input = 0, output = 0, cacheRead = 0, cacheWrite = 0;
};

class Conversation
{
public:
    Conversation (Controls& controls, Transport transport);

    // Envía un mensaje del músico, ejecuta las herramientas que pida el batería y devuelve su
    // respuesta final. Si falla, devuelve "" y deja el motivo en error (la conversación queda
    // como estaba antes del mensaje).
    juce::String send (const juce::String& text, const Config& config, juce::String& error);

    const juce::Array<juce::var>& history() const { return messages; }
    Usage usage() const { return total; }
    void clear() { messages.clear(); }

    static constexpr int maxExchanges = 12;

    // Piezas expuestas para los tests
    juce::var buildRequest (const Config& config) const;
    static juce::StringPairArray headers (const Config& config);
    static juce::var tools();
    static juce::String systemPrompt();

private:
    juce::var runTool (const juce::var& toolUse);
    void forgetOldExchanges();

    Controls& controls;
    Transport transport;
    juce::Array<juce::var> messages;
    Usage total;
};

// Hilo propio del batería: hace send() fuera del hilo de mensajes. Al destruirlo pide salir, corta
// la petición HTTP en curso (httpTransport lo comprueba) y espera poco; si ya se ha pedido salir,
// no avisa con la respuesta.
class Worker : private juce::Thread
{
public:
    using Done = std::function<void (const juce::String& reply, const juce::String& error, Usage usage)>;

    explicit Worker (Conversation& conversation);
    ~Worker() override;

    // Lanza una petición; onDone se llama en el hilo del batería. false si sigue otra en curso.
    bool start (const juce::String& text, const Config& config, Done onDone);

    static constexpr int stopTimeoutMs = 1500;

private:
    void run() override;

    Conversation& conversation;
    juce::String text;
    Config config;
    Done onDone;
};
} // namespace agent
