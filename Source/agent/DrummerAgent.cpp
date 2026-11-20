#include "DrummerAgent.h"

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
} // namespace

Conversation::Conversation (Controls& c, Transport t) : controls (c), transport (std::move (t)) {}

juce::StringPairArray Conversation::headers (const Config& config)
{
    juce::StringPairArray h;
    h.set ("Content-Type", "application/json");
    h.set ("Authorization", "Bearer " + config.license);
    return h;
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
        error = controls.setParameter (in["name"].toString(), (double) in["value"]);
    else if (name == "set_section")
        error = controls.setSection ((int) in["section"], in["setting"].toString(), (double) in["value"]);
    else
        error = juce::String::fromUTF8 ("Esta versión del plugin no sabe hacer esto: ") + name;

    auto block = object ({ { "type", "tool_result" },
                           { "tool_use_id", toolUse["id"] },
                           { "content", error.isNotEmpty() ? error : result.isNotEmpty() ? result : juce::String ("Hecho") } });
    if (error.isNotEmpty())
        block.getDynamicObject()->setProperty ("is_error", true);
    return block;
}

juce::String Conversation::send (const juce::String& text, const Config& config, juce::String& error, juce::String& errorCode)
{
    const int start = messages.size();
    messages.add (object ({ { "role", "user" }, { "content", text } }));
    auto rollback = [&] (const juce::String& why, const juce::String& code)
    {
        // Lo que no terminó no queda en la conversación: la siguiente petición es la de antes + el mensaje nuevo
        messages.removeRange (start, messages.size() - start);
        error = why;
        errorCode = code;
        return juce::String();
    };

    if (config.license.isEmpty())
        return rollback (juce::String::fromUTF8 ("Activa tu licencia para hablar con el batería."), "invalid_license");

    const auto url = config.baseUrl.trimCharactersAtEnd ("/") + "/api/v1/drummer/messages";
    for (int turn = 0; turn < 10; ++turn)
    {
        const auto body = object ({ { "messages", juce::var (messages) }, { "plugin_version", config.pluginVersion } });
        int status = 0;
        juce::String transportError;
        const auto response = transport (url, headers (config), juce::JSON::toString (body, true), status, transportError);
        if (response.isVoid() || response.isUndefined())
            return rollback (transportError.isNotEmpty() ? transportError : juce::String::fromUTF8 ("El servicio del batería no responde."),
                             "unreachable");

        const auto& err = response["error"];
        if (status >= 400 || err.isObject())
        {
            if (err["balance"].isString())
                lastBalance = err["balance"].toString();
            const auto code = err["code"].toString();
            if (code == "conversation_too_long")
                messages.clear(); // la siguiente vez empieza de cero
            return rollback (err["message"].toString().isNotEmpty() ? err["message"].toString()
                                                                    : "Error " + juce::String (status),
                             code.isNotEmpty() ? code : "http_" + juce::String (status));
        }

        if (response["balance"].isString())
            lastBalance = response["balance"].toString();

        // La respuesta entera (razonamiento incluido) vuelve tal cual en la siguiente petición
        const auto content = response["message"]["content"];
        messages.add (object ({ { "role", "assistant" }, { "content", content } }));

        const auto stop = response["message"]["stop_reason"].toString();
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
    return rollback (juce::String::fromUTF8 ("El batería ha dado demasiadas vueltas sin terminar. Prueba a pedirlo de otra forma."),
                     "too_many_turns");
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
                           .withConnectionTimeoutMs (130000)
                           .withStatusCode (&status);
        auto stream = juce::URL (url).withPOSTData (body).createInputStream (options);
        if (stream == nullptr)
        {
            error = juce::String::fromUTF8 ("No se pudo conectar con el servicio del batería. ¿Hay conexión a internet?");
            return {};
        }
        const auto text = stream->readEntireStreamAsString();
        auto parsed = juce::JSON::parse (text);
        if (parsed.isVoid())
            error = juce::String::fromUTF8 ("Respuesta no válida del servicio (") + juce::String (status) + ")";
        return parsed;
    };
}
} // namespace agent
