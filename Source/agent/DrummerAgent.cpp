#include "DrummerAgent.h"
#include <cmath>

namespace agent
{
namespace
{
juce::var object (std::initializer_list<std::pair<const char*, juce::var>> fields)
{
    auto* o = new juce::DynamicObject();
    for (auto& [k, v] : fields)
        o->setProperty (k, v);
    return juce::var (o);
}

juce::var array (std::initializer_list<juce::var> items)
{
    juce::Array<juce::var> a;
    for (auto& v : items)
        a.add (v);
    return juce::var (a);
}

juce::var strictTool (const char* name, const juce::String& description, juce::var properties, juce::var required)
{
    return object ({ { "name", name },
                     { "description", description },
                     { "strict", true },
                     { "input_schema", object ({ { "type", "object" },
                                                 { "properties", properties },
                                                 { "required", required },
                                                 { "additionalProperties", false } }) } });
}

// Lo que manda el modelo es una entrada no fiable: solo pasan números finitos de verdad
bool finiteNumber (const juce::var& v, double& out)
{
    if (! (v.isDouble() || v.isInt() || v.isInt64()))
        return false;
    out = (double) v;
    return std::isfinite (out);
}

bool integer (const juce::var& v, int& out)
{
    if (! (v.isInt() || v.isInt64()))
        return false;
    out = (int) juce::jlimit ((juce::int64) -1, (juce::int64) 100000, (juce::int64) v);
    return true;
}

juce::String errorMessage (const juce::var& response, int status)
{
    const auto message = response["error"]["message"].toString();
    if (status == 401)
        return juce::String::fromUTF8 ("La clave de la API no es válida.");
    if (status == 429)
        return juce::String::fromUTF8 ("Demasiadas peticiones seguidas: prueba en unos segundos.");
    if (status == 529 || status >= 500)
        return juce::String::fromUTF8 ("El servicio está saturado o caído ahora mismo: prueba en un rato.");
    return message.isNotEmpty() ? message : "Error " + juce::String (status);
}
} // namespace

Conversation::Conversation (Controls& c, Transport t) : controls (c), transport (std::move (t)) {}

juce::String Conversation::systemPrompt()
{
    return juce::String::fromUTF8 (R"(Eres el batería de la banda dentro de deGuevara Drummer, un plugin de Ableton. El músico ha grabado una toma (guitarra, voz...) y tú tocas la batería sobre ella. Te habla como a un batería de sesión: «más contundente en el estribillo», «el puente más tranquilo», «no metas tantos redobles».

Qué controlas:
- Estilo (set_style).
- Parámetros globales (set_parameter):
  - intensity (0-1): fuerza y energía general.
  - complexity (0-1): cuánto adorna. Hasta 0.6 es un 4/4 llano; desde 0.6 el bombo responde en el segundo compás de cada frase; desde 0.65 entran notas fantasma de caja; desde 0.75, bombo doble; desde 0.8, charles en semicorcheas en las partes fuertes; desde 0.85 deja el patrón de manual y toca grooves de baterías reales del dataset, más variados.
  - feel (-30 a 30 ms): negativo va por delante del tiempo, positivo por detrás.
  - humanize (0-1): 0 cuantizado, 0.5 como lo tocaría una persona, 1 más suelto.
  - follow (0-1): cuánto sigue el bombo los acentos graves de la toma.
  - room (0-1): cuánta sala.
  - volume (dB, -36 a 6).
- Por sección (set_section, índices de get_song):
  - fill: 1 para hacer redoble al final de la sección, 0 para no hacerlo.
  - crash: 1 para crash al entrar, 0 para no.
  - intensity: de -0.5 a 0.5 sobre la intensidad global, solo en esa sección.

Cómo trabajar:
- Antes de tocar nada por sección, llama a get_song para ver la estructura (las secciones se numeran desde 0; los compases que ve el músico empiezan en 1).
- Traduce lo que pide a cambios concretos y hazlos. Si es ambiguo, haz lo más probable y dilo; no hagas preguntas salvo que no haya forma razonable de decidir.
- Haz cambios moderados (0.1-0.2 en un parámetro) salvo que pida algo claro y grande.
- Si pide algo que el plugin no sabe hacer (por ejemplo, abrir el charles en una parte o cambiar el patrón de un compás concreto), dilo con franqueza y ofrece lo más parecido que sí puedes hacer.
- Responde como un batería en un ensayo: corto, en el idioma del músico, diciendo qué has cambiado y dónde. Sin listas largas ni jerga técnica del plugin.)");
}

juce::var Conversation::tools()
{
    const auto emptyProps = juce::var (new juce::DynamicObject());
    return array ({
        strictTool ("get_song",
                    juce::String::fromUTF8 ("Estructura de la canción detectada y ajustes actuales del batería: tempo, secciones (índice, compases, papel, energía, fill, crash, intensidad de la sección) y parámetros globales."),
                    emptyProps, juce::var (juce::Array<juce::var>())),
        strictTool ("set_style",
                    juce::String::fromUTF8 ("Cambia el estilo de la batería."),
                    object ({ { "style", object ({ { "type", "string" },
                                                   { "enum", array ({ "Rock", "Pop", "Funk", "Hip-hop", "Latino", "Shuffle" }) } }) } }),
                    array ({ "style" })),
        strictTool ("set_parameter",
                    juce::String::fromUTF8 ("Cambia un parámetro global: intensity, complexity, humanize, follow y room van de 0 a 1; feel en ms de -30 (delante) a 30 (detrás); volume en dB de -36 a 6."),
                    object ({ { "name", object ({ { "type", "string" },
                                                  { "enum", array ({ "intensity", "complexity", "feel", "humanize", "follow", "room", "volume" }) } }) },
                              { "value", object ({ { "type", "number" } }) } }),
                    array ({ "name", "value" })),
        strictTool ("set_section",
                    juce::String::fromUTF8 ("Cambia un ajuste de una sección (índice de get_song): fill 1/0, crash 1/0, intensity de -0.5 a 0.5 sobre la global."),
                    object ({ { "section", object ({ { "type", "integer" } }) },
                              { "setting", object ({ { "type", "string" }, { "enum", array ({ "fill", "crash", "intensity" }) } }) },
                              { "value", object ({ { "type", "number" } }) } }),
                    array ({ "section", "setting", "value" })),
    });
}

juce::StringPairArray Conversation::headers (const Config& config)
{
    juce::StringPairArray h;
    h.set ("Content-Type", "application/json");
    h.set ("x-api-key", config.apiKey);
    h.set ("anthropic-version", "2026-10-21");
    h.set ("anthropic-beta", "server-side-fallback-2026-07-01");
    return h;
}

juce::var Conversation::buildRequest (const Config& config) const
{
    return object ({
        { "model", config.model },
        { "max_tokens", 16000 },
        { "system", array ({ object ({ { "type", "text" }, { "text", systemPrompt() } }) }) },
        { "tools", tools() },
        { "messages", juce::var (messages) },
        { "output_config", object ({ { "effort", "medium" } }) },
        // Si un filtro de seguridad rechaza la petición por error, la API la repite con otro modelo
        { "fallbacks", "default" },
        // Caché automática: cada turno solo paga entero lo nuevo
        { "cache_control", object ({ { "type", "ephemeral" } }) },
    });
}

juce::var Conversation::runTool (const juce::var& toolUse)
{
    const auto name = toolUse["name"].toString();
    const auto& in = toolUse["input"];
    juce::String result, error;

    if (name == "get_song")
        result = juce::JSON::toString (controls.describeSong(), true);
    else if (name == "set_style")
        error = controls.setStyle (in["style"].toString());
    else if (name == "set_parameter")
    {
        double value = 0.0;
        error = finiteNumber (in["value"], value) ? controls.setGlobal (in["name"].toString(), value)
                                                  : juce::String::fromUTF8 ("value tiene que ser un número");
    }
    else if (name == "set_section")
    {
        double value = 0.0;
        int section = 0;
        error = ! integer (in["section"], section) ? juce::String::fromUTF8 ("section tiene que ser un número entero")
              : ! finiteNumber (in["value"], value) ? juce::String::fromUTF8 ("value tiene que ser un número")
              : controls.setSection (section, in["setting"].toString(), value);
    }
    else
        error = "Herramienta desconocida: " + name;

    auto block = object ({ { "type", "tool_result" },
                           { "tool_use_id", toolUse["id"] },
                           { "content", error.isNotEmpty() ? error : result.isNotEmpty() ? result : juce::String ("Hecho") } });
    if (error.isNotEmpty())
        block.getDynamicObject()->setProperty ("is_error", true);
    return block;
}

// Un intercambio empieza en cada mensaje de texto del músico (los resultados de herramientas
// también van como «user», pero con una lista). Se quitan los más antiguos enteros, así cada
// tool_use sigue teniendo su resultado al lado.
void Conversation::forgetOldExchanges()
{
    juce::Array<int> starts;
    for (int i = 0; i < messages.size(); ++i)
        if (messages[i]["role"].toString() == "user" && messages[i]["content"].isString())
            starts.add (i);
    const int keep = maxExchanges - 1; // deja sitio para el que llega
    if (starts.size() > keep)
        messages.removeRange (0, starts[starts.size() - keep]);
}

juce::String Conversation::send (const juce::String& text, const Config& config, juce::String& error)
{
    forgetOldExchanges();
    const int start = messages.size();
    messages.add (object ({ { "role", "user" }, { "content", text } }));
    auto rollback = [&] (const juce::String& why)
    {
        // Lo que no terminó no queda en la conversación: la siguiente petición es la de antes + el mensaje nuevo
        messages.removeRange (start, messages.size() - start);
        error = why;
        return juce::String();
    };

    const auto url = config.baseUrl.trimCharactersAtEnd ("/") + "/v1/messages";
    for (int turn = 0; turn < 10; ++turn)
    {
        int status = 0;
        juce::String transportError;
        const auto response = transport (url, headers (config), juce::JSON::toString (buildRequest (config), true), status, transportError);
        if (response.isVoid() || response.isUndefined())
            return rollback (transportError.isNotEmpty() ? transportError : juce::String::fromUTF8 ("No hay respuesta del servicio."));
        if (status >= 400 || response["type"].toString() == "error")
            return rollback (errorMessage (response, status));

        const auto& u = response["usage"];
        total.input += (juce::int64) u["input_tokens"];
        total.output += (juce::int64) u["output_tokens"];
        total.cacheRead += (juce::int64) u["cache_read_input_tokens"];
        total.cacheWrite += (juce::int64) u["cache_creation_input_tokens"];

        // La respuesta entera (razonamiento incluido) vuelve tal cual en la siguiente petición
        const auto content = response["content"];
        messages.add (object ({ { "role", "assistant" }, { "content", content } }));

        const auto stop = response["stop_reason"].toString();
        if (stop == "tool_use")
        {
            juce::Array<juce::var> results; // todos los resultados juntos, en un solo mensaje
            if (auto* blocks = content.getArray())
                for (auto& b : *blocks)
                    if (b["type"].toString() == "tool_use")
                        results.add (runTool (b));
            messages.add (object ({ { "role", "user" }, { "content", juce::var (results) } }));
            continue;
        }

        juce::StringArray texts;
        if (auto* blocks = content.getArray())
            for (auto& b : *blocks)
                if (b["type"].toString() == "text")
                    texts.add (b["text"].toString());
        auto reply = texts.joinIntoString ("\n").trim();
        if (stop == "refusal" && reply.isEmpty())
            reply = juce::String::fromUTF8 ("Con eso no te puedo ayudar.");
        if (stop == "max_tokens")
            reply += juce::String::fromUTF8 (" (respuesta cortada)");
        return reply;
    }
    return rollback (juce::String::fromUTF8 ("El batería ha dado demasiadas vueltas sin terminar. Prueba a pedirlo de otra forma."));
}

Transport httpTransport()
{
    return [] (const juce::String& url, const juce::StringPairArray& headers, const juce::String& body,
               int& status, juce::String& error) -> juce::var
    {
        juce::String headerText;
        for (auto& key : headers.getAllKeys())
            headerText << key << ": " << headers[key] << "\r\n";

        auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inPostData)
                           .withExtraHeaders (headerText)
                           .withConnectionTimeoutMs (90000)
                           .withStatusCode (&status)
                           // Se llama mientras se espera la respuesta: false la corta si el hilo tiene que salir
                           .withProgressCallback ([] (int, int) { return ! juce::Thread::currentThreadShouldExit(); });
        auto stream = juce::URL (url).withPOSTData (body).createInputStream (options);
        if (stream == nullptr)
        {
            error = juce::String::fromUTF8 ("No se pudo conectar con el servicio. ¿Hay conexión a internet?");
            return {};
        }
        const auto text = stream->readEntireStreamAsString();
        auto parsed = juce::JSON::parse (text);
        if (parsed.isVoid())
            error = juce::String::fromUTF8 ("Respuesta no válida del servicio (") + juce::String (status) + ")";
        return parsed;
    };
}

Worker::Worker (Conversation& c) : juce::Thread ("Drummer agent"), conversation (c) {}

Worker::~Worker()
{
    stopThread (stopTimeoutMs);
}

bool Worker::start (const juce::String& newText, const Config& newConfig, Done newOnDone)
{
    // Si la anterior ya ha respondido, el hilo está terminando: se le deja acabar
    if (! waitForThreadToExit (1000))
        return false;
    text = newText;
    config = newConfig;
    onDone = std::move (newOnDone);
    return startThread();
}

void Worker::run()
{
    juce::String error;
    const auto reply = conversation.send (text, config, error);
    if (! threadShouldExit())
        onDone (reply, error, conversation.usage());
}
} // namespace agent
