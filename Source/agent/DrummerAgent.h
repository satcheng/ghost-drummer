#pragma once
#include <juce_core/juce_core.h>
#include <functional>

// El batería con el que se habla: Claude (API de Anthropic) con herramientas que tocan lo mismo
// que la interfaz (estilo, intensidad, complejidad... y fill, crash e intensidad por sección).
//
// - La conversación solo crece: cada respuesta se guarda entera (con su razonamiento) y nunca se
//   edita lo ya enviado.
// - send() bloquea mientras dura la llamada: se usa desde un hilo propio, nunca el de audio ni el
//   de mensajes.
// - La URL base es configurable: hoy la API de Anthropic con la clave del usuario; mañana un
//   servidor propio que mida el consumo y cobre por gasto.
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

    // Piezas expuestas para los tests
    juce::var buildRequest (const Config& config) const;
    static juce::StringPairArray headers (const Config& config);
    static juce::var tools();
    static juce::String systemPrompt();

private:
    juce::var runTool (const juce::var& toolUse);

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
