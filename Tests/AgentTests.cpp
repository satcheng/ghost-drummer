#include "agent/DrummerAgent.h"

namespace
{
// El plugin de mentira: apunta lo que el batería cambia
struct FakeControls : agent::Controls
{
    juce::StringArray calls;
    juce::var describeSong() override
    {
        calls.add ("get_song");
        auto* o = new juce::DynamicObject();
        o->setProperty ("bpm", 105);
        return juce::var (o);
    }
    juce::String setStyle (const juce::String& s) override { calls.add ("style " + s); return {}; }
    juce::String setParameter (const juce::String& n, double v) override { calls.add (n + " " + juce::String (v, 2)); return {}; }
    juce::String setSection (int s, const juce::String& what, double v) override
    {
        if (s > 3)
            return juce::String::fromUTF8 ("No existe la sección ") + juce::String (s);
        calls.add ("section " + juce::String (s) + " " + what + " " + juce::String (v, 2));
        return {};
    }
};

// Respuestas de la API guionizadas; guarda las peticiones que recibe
struct FakeApi
{
    juce::StringArray replies; // JSON de cada respuesta, en orden
    int status = 200;
    juce::Array<juce::var> requests;
    juce::StringPairArray lastHeaders;
    juce::String lastUrl;

    agent::Transport transport()
    {
        return [this] (const juce::String& url, const juce::StringPairArray& h, const juce::String& body, int& st, juce::String& err) -> juce::var
        {
            lastUrl = url;
            lastHeaders = h;
            requests.add (juce::JSON::parse (body));
            st = status;
            if (replies.isEmpty())
            {
                err = "sin red";
                return {};
            }
            auto r = juce::JSON::parse (replies[0]);
            replies.remove (0);
            return r;
        };
    }
};

// Respuestas del servicio de deGuevara (POST /api/v1/drummer/messages)
const char* toolTurn = R"({"message":{"stop_reason":"tool_use","model":"claude-opus-5-5",
  "content":[{"type":"thinking","thinking":"","signature":"sig1"},
             {"type":"tool_use","id":"t1","name":"set_parameter","input":{"name":"intensity","value":0.8}},
             {"type":"tool_use","id":"t2","name":"set_section","input":{"section":2,"setting":"fill","value":0}},
             {"type":"tool_use","id":"t3","name":"set_section","input":{"section":9,"setting":"crash","value":1}}]},
  "charged_micros":20000,"balance_micros":4980000,"balance":"4,98 €"})";

const char* finalTurn = R"({"message":{"stop_reason":"end_turn","model":"claude-opus-5-5",
  "content":[{"type":"text","text":"Hecho: más caña y sin redoble antes del estribillo."}]},
  "charged_micros":10000,"balance_micros":4970000,"balance":"4,97 €"})";
} // namespace

class AgentTests : public juce::UnitTest
{
public:
    AgentTests() : juce::UnitTest ("Agente", "deGuevara") {}

    void runTest() override
    {
        agent::Config config;
        config.license = "DG1-licencia-de-prueba";
        config.baseUrl = "https://bateria.test/";
        config.pluginVersion = "0.1.0";

        beginTest ("El batería usa sus herramientas y responde, con el saldo");
        {
            FakeControls controls;
            FakeApi api;
            api.replies = { juce::String::fromUTF8 (toolTurn), juce::String::fromUTF8 (finalTurn) };
            agent::Conversation chat (controls, api.transport());
            juce::String error, code;
            const auto reply = chat.send (juce::String::fromUTF8 ("Dale más caña y quita el redoble de la sección 2"), config, error, code);

            expectEquals (reply, juce::String::fromUTF8 ("Hecho: más caña y sin redoble antes del estribillo."));
            expect (error.isEmpty());
            expect (controls.calls.contains ("intensity 0.80"));
            expect (controls.calls.contains ("section 2 fill 0.00"));
            expectEquals (chat.balance(), juce::String::fromUTF8 ("4,97 €"));

            // usuario, asistente (herramientas), usuario (los 3 resultados juntos), asistente (texto)
            const auto& h = chat.history();
            expectEquals (h.size(), 4);
            expectEquals (h[2]["content"].getArray()->size(), 3);
            const auto& bad = (*h[2]["content"].getArray())[2];
            expect ((bool) bad["is_error"], "la sección que no existe vuelve como error");
            expectEquals (bad["tool_use_id"].toString(), juce::String ("t3"));

            // El razonamiento vuelve tal cual en la segunda petición
            expectEquals (api.requests.size(), 2);
            const auto& resent = (*api.requests[1]["messages"].getArray())[1]["content"];
            expectEquals (resent[0]["signature"].toString(), juce::String ("sig1"));
        }

        beginTest ("Petición al servicio: licencia como credencial y solo la conversación");
        {
            FakeControls controls;
            FakeApi api;
            api.replies = { juce::String::fromUTF8 (finalTurn) };
            agent::Conversation chat (controls, api.transport());
            juce::String error, code;
            chat.send ("Hola", config, error, code);
            expectEquals (api.lastUrl, juce::String ("https://bateria.test/api/v1/drummer/messages"));
            expectEquals (api.lastHeaders["Authorization"], juce::String ("Bearer DG1-licencia-de-prueba"));
            expect (api.lastHeaders["x-api-key"].isEmpty(), "ninguna clave de Anthropic sale del plugin");
            const auto& req = api.requests[0];
            expectEquals (req["plugin_version"].toString(), juce::String ("0.1.0"));
            expect (req["model"].isVoid() && req["tools"].isVoid() && req["system"].isVoid(), "modelo, herramientas e instrucciones son del servicio");
        }

        beginTest ("Sin saldo: código para ofrecer recarga, saldo y conversación intacta");
        {
            FakeControls controls;
            FakeApi api;
            api.status = 402;
            api.replies = { juce::String::fromUTF8 (R"({"error":{"code":"insufficient_credit","message":"No te queda saldo para hablar con el batería.","balance_micros":0,"balance":"0,00 €"}})") };
            agent::Conversation chat (controls, api.transport());
            juce::String error, code;
            expect (chat.send ("Hola", config, error, code).isEmpty());
            expectEquals (code, juce::String ("insufficient_credit"));
            expect (error.contains ("saldo"));
            expectEquals (chat.balance(), juce::String::fromUTF8 ("0,00 €"));
            expectEquals (chat.history().size(), 0);
        }

        beginTest ("Sin red o sin licencia, la conversación queda como estaba");
        {
            FakeControls controls;
            FakeApi api;
            agent::Conversation chat (controls, api.transport());
            juce::String error, code;
            expect (chat.send ("Hola", config, error, code).isEmpty());
            expectEquals (code, juce::String ("unreachable"));
            expectEquals (chat.history().size(), 0);

            auto noLicense = config;
            noLicense.license = {};
            expect (chat.send ("Hola", noLicense, error, code).isEmpty());
            expectEquals (code, juce::String ("invalid_license"));
            expectEquals (api.requests.size(), 1, "sin licencia ni se llama al servicio");
        }

        beginTest ("Conversación demasiado larga: la siguiente empieza de cero");
        {
            FakeControls controls;
            FakeApi api;
            api.replies = { juce::String::fromUTF8 (finalTurn) };
            agent::Conversation chat (controls, api.transport());
            juce::String error, code;
            chat.send ("Hola", config, error, code);
            expectEquals (chat.history().size(), 2);
            api.status = 413;
            api.replies = { juce::String::fromUTF8 (R"({"error":{"code":"conversation_too_long","message":"La conversación es demasiado larga: empieza una nueva."}})") };
            chat.send ("Otra cosa", config, error, code);
            expectEquals (code, juce::String ("conversation_too_long"));
            expectEquals (chat.history().size(), 0);
        }

        beginTest ("Un rechazo se queda en la conversación con su mensaje");
        {
            FakeControls controls;
            FakeApi api;
            api.replies = { R"({"message":{"stop_reason":"refusal","content":[],"model":"claude-opus-5-5"},"balance":"1,00 €"})" };
            agent::Conversation chat (controls, api.transport());
            juce::String error, code;
            expect (chat.send ("algo", config, error, code).isNotEmpty());
            expectEquals (chat.history().size(), 2);
        }
    }
};

static AgentTests agentTests;
