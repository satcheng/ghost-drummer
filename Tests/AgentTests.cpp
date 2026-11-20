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

const char* toolTurn = R"({"type":"message","role":"assistant","stop_reason":"tool_use",
  "content":[{"type":"thinking","thinking":"","signature":"sig1"},
             {"type":"tool_use","id":"t1","name":"set_parameter","input":{"name":"intensity","value":0.8}},
             {"type":"tool_use","id":"t2","name":"set_section","input":{"section":2,"setting":"fill","value":0}},
             {"type":"tool_use","id":"t3","name":"set_section","input":{"section":9,"setting":"crash","value":1}}],
  "usage":{"input_tokens":1000,"output_tokens":50,"cache_read_input_tokens":0,"cache_creation_input_tokens":800}})";

const char* finalTurn = R"({"type":"message","role":"assistant","stop_reason":"end_turn",
  "content":[{"type":"text","text":"Hecho: más caña y sin redoble antes del estribillo."}],
  "usage":{"input_tokens":1200,"output_tokens":30,"cache_read_input_tokens":800,"cache_creation_input_tokens":0}})";
} // namespace

class AgentTests : public juce::UnitTest
{
public:
    AgentTests() : juce::UnitTest ("Agente", "deGuevara") {}

    void runTest() override
    {
        agent::Config config;
        config.apiKey = "clave-de-prueba";

        beginTest ("El batería usa sus herramientas y responde");
        {
            FakeControls controls;
            FakeApi api;
            api.replies = { juce::String::fromUTF8 (toolTurn), juce::String::fromUTF8 (finalTurn) };
            agent::Conversation chat (controls, api.transport());
            juce::String error;
            const auto reply = chat.send (juce::String::fromUTF8 ("Dale más caña y quita el redoble de la sección 2"), config, error);

            expectEquals (reply, juce::String::fromUTF8 ("Hecho: más caña y sin redoble antes del estribillo."));
            expect (error.isEmpty());
            expect (controls.calls.contains ("intensity 0.80"));
            expect (controls.calls.contains ("section 2 fill 0.00"));

            // usuario, asistente (herramientas), usuario (los 3 resultados juntos), asistente (texto)
            const auto& h = chat.history();
            expectEquals (h.size(), 4);
            expectEquals (h[2]["role"].toString(), juce::String ("user"));
            expectEquals (h[2]["content"].getArray()->size(), 3);
            const auto& bad = (*h[2]["content"].getArray())[2];
            expect ((bool) bad["is_error"], "la sección que no existe vuelve como error");
            expectEquals (bad["tool_use_id"].toString(), juce::String ("t3"));

            // El razonamiento vuelve tal cual en la segunda petición
            expectEquals (api.requests.size(), 2);
            const auto& resent = (*api.requests[1]["messages"].getArray())[1]["content"];
            expectEquals (resent[0]["signature"].toString(), juce::String ("sig1"));

            expectEquals ((int) chat.usage().input, 2200);
            expectEquals ((int) chat.usage().output, 80);
            expectEquals ((int) chat.usage().cacheRead, 800);
        }

        beginTest ("Petición: modelo, cabeceras y herramientas estrictas");
        {
            FakeControls controls;
            FakeApi api;
            api.replies = { juce::String::fromUTF8 (finalTurn) };
            agent::Conversation chat (controls, api.transport());
            juce::String error;
            chat.send ("Hola", config, error);
            expectEquals (api.lastUrl, juce::String ("https://api.anthropic.com/v1/messages"));
            expectEquals (api.lastHeaders["x-api-key"], juce::String ("clave-de-prueba"));
            expectEquals (api.lastHeaders["anthropic-version"], juce::String ("2026-10-21"));
            const auto& req = api.requests[0];
            expectEquals (req["model"].toString(), juce::String ("claude-opus-5-5"));
            expect (req["thinking"].isVoid(), "Opus 5.5 piensa siempre: no se manda thinking");
            for (auto& t : *req["tools"].getArray())
            {
                expect ((bool) t["strict"]);
                expect (! (bool) t["input_schema"]["additionalProperties"]);
            }
        }

        beginTest ("Sin red o con error de la API, la conversación queda como estaba");
        {
            FakeControls controls;
            FakeApi api;
            agent::Conversation chat (controls, api.transport());
            juce::String error;
            expect (chat.send ("Hola", config, error).isEmpty());
            expect (error.isNotEmpty());
            expectEquals (chat.history().size(), 0);

            api.status = 401;
            api.replies = { R"({"type":"error","error":{"type":"authentication_error","message":"invalid x-api-key"}})" };
            error = {};
            chat.send ("Hola", config, error);
            expect (error.contains (juce::String::fromUTF8 ("clave")));
            expectEquals (chat.history().size(), 0);
        }

        beginTest ("Un rechazo se queda en la conversación con su mensaje");
        {
            FakeControls controls;
            FakeApi api;
            api.replies = { R"({"type":"message","stop_reason":"refusal","content":[],"usage":{"input_tokens":10,"output_tokens":0}})" };
            agent::Conversation chat (controls, api.transport());
            juce::String error;
            expect (chat.send ("algo", config, error).isNotEmpty());
            expectEquals (chat.history().size(), 2);
        }
    }
};

static AgentTests agentTests;
