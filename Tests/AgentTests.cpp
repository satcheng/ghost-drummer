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
    juce::String setGlobal (const juce::String& n, double v) override { calls.add (n + " " + juce::String (v, 2)); return {}; }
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

        // Lo que pide el modelo es una entrada no fiable: un número que no es número no llega al plugin
        beginTest ("Valores que no son números finitos vuelven como error");
        {
            FakeControls controls;
            FakeApi api;
            api.replies = { R"({"type":"message","role":"assistant","stop_reason":"tool_use",
  "content":[{"type":"tool_use","id":"t1","name":"set_parameter","input":{"name":"volume","value":1e400}},
             {"type":"tool_use","id":"t2","name":"set_section","input":{"section":1,"setting":"intensity","value":"mucho"}},
             {"type":"tool_use","id":"t3","name":"set_section","input":{"section":"1","setting":"fill","value":1}}],
  "usage":{"input_tokens":10,"output_tokens":5}})", juce::String::fromUTF8 (finalTurn) };
            agent::Conversation chat (controls, api.transport());
            juce::String error;
            chat.send ("Sube el volumen", config, error);
            expect (controls.calls.isEmpty(), controls.calls.joinIntoString (", "));
            const auto& results = *chat.history()[2]["content"].getArray();
            expectEquals (results.size(), 3);
            for (auto& r : results)
                expect ((bool) r["is_error"]);
        }

        beginTest ("Solo recuerda los últimos mensajes, sin partir un intercambio");
        {
            FakeControls controls;
            FakeApi api;
            agent::Conversation chat (controls, api.transport());
            for (int i = 0; i < agent::Conversation::maxExchanges + 5; ++i)
            {
                // Uno de cada tres usa herramientas: su resultado tiene que seguir junto a su tool_use
                if (i % 3 == 0)
                    api.replies.add (juce::String::fromUTF8 (toolTurn));
                api.replies.add (juce::String::fromUTF8 (finalTurn));
                juce::String error;
                chat.send ("Mensaje " + juce::String (i), config, error);
                expect (error.isEmpty(), error);
            }
            const auto& h = chat.history();
            int texts = 0;
            for (auto& m : h)
                if (m["role"].toString() == "user" && m["content"].isString())
                    ++texts;
            expectEquals (texts, agent::Conversation::maxExchanges);
            expect (h[0]["role"].toString() == "user" && h[0]["content"].isString(), "empieza por un mensaje del músico");
            expectEquals (h[0]["content"].toString(), "Mensaje " + juce::String (5));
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

        beginTest ("Cerrar el plugin corta la petición en curso sin esperarla");
        {
            // Un servidor local que acepta la conexión y nunca responde
            juce::StreamingSocket server;
            expect (server.createListener (0, "127.0.0.1"));

            FakeControls controls;
            agent::Conversation chat (controls, agent::httpTransport());
            agent::Config local = config;
            local.baseUrl = "http://127.0.0.1:" + juce::String (server.getBoundPort());

            std::atomic<bool> answered { false };
            auto worker = std::make_unique<agent::Worker> (chat);
            expect (worker->start ("Hola", local, [&] (const juce::String&, const juce::String&, agent::Usage) { answered = true; }));

            // La petición ha llegado y espera respuesta
            expect (server.waitUntilReady (true, 5000) == 1, "la petición llega al servidor");
            std::unique_ptr<juce::StreamingSocket> connection (server.waitForNextConnection());
            expect (connection != nullptr);
            juce::Thread::sleep (200);

            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            worker.reset();
            const auto elapsed = juce::Time::getMillisecondCounterHiRes() - t0;
            expect (elapsed < 500.0, "el destructor vuelve enseguida (" + juce::String (elapsed, 0) + " ms)");

            juce::Thread::sleep (100);
            expect (! answered, "no avisa con la respuesta después de cerrar");
        }
    }
};

static AgentTests agentTests;
