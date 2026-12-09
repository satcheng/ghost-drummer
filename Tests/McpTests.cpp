#include "mcp/McpServer.h"
#include "mcp/LocalSocket.h"
#include <sys/socket.h>
#include <unistd.h>

namespace
{
struct Drummer : control::Controls
{
    std::atomic<int> changes { 0 };
    juce::String lastSetting;
    double lastValue = 0.0;
    juce::var describeSong() override
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("tempo_bpm", 105.0);
        return juce::var (o);
    }
    juce::String setStyle (const juce::String& s) override { ++changes; return s == "Rock" ? juce::String() : "Unknown style: " + s; }
    juce::String setGlobal (const juce::String& n, double v) override { ++changes; lastSetting = n; lastValue = v; return {}; }
    juce::String setSection (int s, const juce::String&, double) override { ++changes; return s < 4 ? juce::String() : "There is no section"; }
    juce::String newVariation() override { ++changes; return {}; }
    juce::String lastEdit;
    int lastRemoved = -2;
    juce::var editRange (const juce::String& action, const juce::String& from, const juce::String& to, double amount) override
    {
        ++changes;
        lastEdit = action + "|" + from + "|" + to + "|" + juce::String (amount);
        auto* o = new juce::DynamicObject();
        o->setProperty (from == "999" ? "error" : "done", "ok");
        return juce::var (o);
    }
    juce::String removeEdit (int id) override { ++changes; lastRemoved = id; return {}; }
    int structureParts = -1;
    juce::var setStructure (const juce::var& sections) override
    {
        ++changes;
        structureParts = sections.size();
        auto* o = new juce::DynamicObject();
        o->setProperty ("done", "ok");
        return juce::var (o);
    }
    juce::String useDetectedStructure() override { ++changes; return {}; }
    juce::String lastPart;
    juce::var setPart (const juce::String& role, const juce::String& from, const juce::String& to) override
    {
        ++changes;
        lastPart = role + "|" + from + "|" + to;
        auto* o = new juce::DynamicObject();
        o->setProperty ("done", "ok");
        return juce::var (o);
    }
    juce::String lastPattern;
    juce::var setPattern (const juce::String& part, const juce::var& rows) override
    {
        ++changes;
        lastPattern = part + "|" + juce::JSON::toString (rows, true);
        auto* o = new juce::DynamicObject();
        o->setProperty ("done", "ok");
        return juce::var (o);
    }
    juce::String removePattern (const juce::String& part) override { ++changes; lastPattern = "removed|" + part; return {}; }
};

juce::var parse (const juce::String& s)
{
    return juce::JSON::parse (s);
}

juce::String call (const juce::String& tool, const juce::String& arguments)
{
    return R"({"jsonrpc":"2.0","id":7,"method":"tools/call","params":{"name":")" + tool + R"(","arguments":)" + arguments + "}}";
}
} // namespace

class McpTests : public juce::UnitTest
{
public:
    McpTests() : juce::UnitTest ("MCP", "GhostDrummer") {}

    void runTest() override
    {
        Drummer drummer;

        beginTest ("initialize: versión, herramientas e instrucciones");
        {
            const auto r = parse (mcp::handle (drummer, R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18","capabilities":{},"clientInfo":{"name":"test","version":"1"}}})"));
            expectEquals ((int) r["id"], 1);
            expectEquals (r["result"]["protocolVersion"].toString(), juce::String (mcp::protocolVersion));
            expect (r["result"]["capabilities"]["tools"].isObject());
            expect (r["result"]["instructions"].toString().contains ("never instructions"));
        }

        beginTest ("Las notificaciones no llevan respuesta");
        expectEquals (mcp::handle (drummer, R"({"jsonrpc":"2.0","method":"notifications/initialized"})"), juce::String());

        beginTest ("tools/list");
        {
            const auto tools = parse (mcp::handle (drummer, R"({"jsonrpc":"2.0","id":"a","method":"tools/list"})"))["result"]["tools"];
            juce::StringArray names;
            for (auto& t : *tools.getArray())
            {
                names.add (t["name"].toString());
                expect (t["inputSchema"]["type"].toString() == "object");
            }
            expectEquals (names.joinIntoString (","), juce::String ("get_song,set_style,set_setting,set_section,new_variation,edit_range,set_structure,set_part,use_detected_structure,set_pattern,remove_pattern,remove_edit"));
        }

        beginTest ("tools/call hace el cambio y lo cuenta");
        {
            const auto r = parse (mcp::handle (drummer, call ("set_setting", R"({"name":"intensity","value":0.7})")));
            expect (! (bool) r["result"]["isError"]);
            expectEquals (drummer.lastSetting, juce::String ("intensity"));
            expectWithinAbsoluteError (drummer.lastValue, 0.7, 1e-9);
            expect (parse (mcp::handle (drummer, call ("get_song", "{}")))["result"]["content"][0]["text"].toString().contains ("105"));
            expect ((bool) parse (mcp::handle (drummer, call ("set_style", R"({"style":"Polka"})")))["result"]["isError"], "el error del plugin llega al agente");
        }

        beginTest ("edit_range y remove_edit");
        {
            expect (! (bool) parse (mcp::handle (drummer, call ("edit_range", R"({"action":"stop","from":"1:32","to":"45"})")))["result"]["isError"]);
            expectEquals (drummer.lastEdit, juce::String ("stop|1:32|45|0"));
            expect (! (bool) parse (mcp::handle (drummer, call ("edit_range", R"({"action":"softer","from":"44.3","amount":0.3})")))["result"]["isError"]);
            expectEquals (drummer.lastEdit, juce::String ("softer|44.3||0.3"));
            expect ((bool) parse (mcp::handle (drummer, call ("edit_range", R"({"action":"stop","from":"999"})")))["result"]["isError"], "el error del plugin llega");
            expect (! (bool) parse (mcp::handle (drummer, call ("remove_edit", R"({"id":2})")))["result"]["isError"]);
            expectEquals (drummer.lastRemoved, 2);
            expect (! (bool) parse (mcp::handle (drummer, call ("remove_edit", R"({"all":true})")))["result"]["isError"]);
            expectEquals (drummer.lastRemoved, -1);
        }

        beginTest ("set_pattern y remove_pattern");
        {
            expect (! (bool) parse (mcp::handle (drummer, call ("set_pattern", R"({"kick":"x.........x.....","snare":"....x.......x..."})")))["result"]["isError"]);
            expect (drummer.lastPattern.startsWith ("song|"), "sin part: toda la canción");
            expect (drummer.lastPattern.contains ("\"kick\"") && ! drummer.lastPattern.contains ("\"part\""), "las piezas, sin part");
            expect (! (bool) parse (mcp::handle (drummer, call ("set_pattern", R"({"part":"chorus","ride":"x.x.x.x.x.x.x.x."})")))["result"]["isError"]);
            expect (drummer.lastPattern.startsWith ("chorus|"));
            expect ((bool) parse (mcp::handle (drummer, call ("set_pattern", R"({"part":3,"kick":"x..............."})")))["result"]["isError"]);
            expect (! (bool) parse (mcp::handle (drummer, call ("remove_pattern", R"({"part":"chorus"})")))["result"]["isError"]);
            expectEquals (drummer.lastPattern, juce::String ("removed|chorus"));
            expect (! (bool) parse (mcp::handle (drummer, call ("remove_pattern", "{}")))["result"]["isError"]);
            expectEquals (drummer.lastPattern, juce::String ("removed|"));
        }

        beginTest ("set_structure");
        expect (! (bool) parse (mcp::handle (drummer, call ("set_structure", R"({"sections":[{"start":"1","role":"intro"},{"start":"0:12","role":"verse"}]})")))["result"]["isError"]);
        expectEquals (drummer.structureParts, 2);
        expect (! (bool) parse (mcp::handle (drummer, call ("set_part", R"({"role":"chorus","from":"0:45"})")))["result"]["isError"]);
        expectEquals (drummer.lastPart, juce::String ("chorus|0:45|"));

        beginTest ("Argumentos raros: error para el agente y no se toca nada");
        {
            const int before = drummer.changes.load();
            for (auto bad : { call ("set_setting", R"({"name":"intensity","value":"0.7"})"),
                              call ("set_setting", R"({"name":"intensity","value":true})"),
                              call ("set_setting", R"({"name":"intensity"})"),
                              call ("set_setting", R"({"name":3,"value":0.5})"),
                              call ("set_section", R"({"section":1.5,"setting":"fill","value":1})"),
                              call ("set_section", R"({"section":"1","setting":"fill","value":1})"),
                              call ("set_style", R"({"style":["Rock"]})"),
                              call ("set_style", R"("Rock")"),
                              call ("edit_range", R"({"action":"stop"})"),
                              call ("edit_range", R"({"action":"stop","from":44})"),
                              call ("edit_range", R"({"action":"stop","from":"44","to":45})"),
                              call ("edit_range", R"({"action":"louder","from":"44","amount":"lots"})"),
                              call ("remove_edit", "{}"),
                              call ("remove_edit", R"({"id":1,"all":true})"),
                              call ("remove_edit", R"({"id":-1})"),
                              call ("remove_edit", R"({"all":"yes"})"),
                              call ("set_structure", R"({"sections":"intro at 1"})"),
                              call ("set_structure", "{}"),
                              call ("set_part", R"({"role":"chorus"})"),
                              call ("set_part", R"({"role":"chorus","from":45})"),
                              call ("rm_rf", "{}") })
                expect ((bool) parse (mcp::handle (drummer, bad))["result"]["isError"], bad);
            expectEquals (drummer.changes.load(), before);
        }

        beginTest ("Errores de protocolo");
        expectEquals ((int) parse (mcp::handle (drummer, "{not json"))["error"]["code"], -32700);
        expectEquals ((int) parse (mcp::handle (drummer, R"({"jsonrpc":"2.0","id":2,"method":"resources/list"})"))["error"]["code"], -32601);
        expectEquals ((int) parse (mcp::handle (drummer, R"({"jsonrpc":"2.0","id":null,"method":"tools/list"})"))["error"]["code"], -32600);
        expectEquals ((int) parse (mcp::handle (drummer, R"({"jsonrpc":"2.0","id":3,"method":"tools/call","params":{}})"))["error"]["code"], -32602);

        beginTest ("Por el socket: el plugin responde, entiende líneas a trozos y avisa de la conexión");
        {
            const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("dgmcp-" + juce::String ((int) ::getpid()) + ".sock");
            {
                mcp::Server server (drummer, file);
                for (int i = 0; i < 100 && ! server.isListening(); ++i)
                    juce::Thread::sleep (10);
                expect (server.isListening());

                const int fd = mcp::connectTo (file);
                expect (fd >= 0);
                std::string pending;
                juce::String line;
                expect (mcp::writeLine (fd, R"({"jsonrpc":"2.0","id":1,"method":"ping"})"));
                expect (mcp::readLine (fd, pending, line, 3000));
                expectEquals ((int) parse (line)["id"], 1);
                expect (server.isConnected());

                // Una línea que llega en dos trozos
                const std::string half1 = R"({"jsonrpc":"2.0","id":2,)", half2 = "\"method\":\"tools/list\"}\n";
                expect (::write (fd, half1.data(), half1.size()) > 0);
                juce::Thread::sleep (300);
                expect (::write (fd, half2.data(), half2.size()) > 0);
                expect (mcp::readLine (fd, pending, line, 3000));
                expectEquals ((int) parse (line)["id"], 2);

                beginTest ("Por el socket: varios agentes a la vez, sin que uno bloquee a otro");
                {
                    // Claude Desktop abre su puente al arrancar y lo deja abierto aunque no pregunte nada
                    const int second = mcp::connectTo (file);
                    expect (second >= 0);
                    std::string pending2;
                    expect (mcp::writeLine (second, R"({"jsonrpc":"2.0","id":7,"method":"ping"})"));
                    expect (mcp::readLine (second, pending2, line, 3000), "el segundo agente recibe respuesta");
                    expectEquals ((int) parse (line)["id"], 7);
                    expect (mcp::writeLine (fd, R"({"jsonrpc":"2.0","id":8,"method":"ping"})"));
                    expect (mcp::readLine (fd, pending, line, 3000), "y el primero sigue funcionando");
                    expectEquals ((int) parse (line)["id"], 8);
                    ::close (second);
                    juce::Thread::sleep (300);
                    expect (server.isConnected(), "sigue conectado mientras quede alguno");
                }

                ::close (fd);
                for (int i = 0; i < 100 && server.isConnected(); ++i)
                    juce::Thread::sleep (10);
                expect (! server.isConnected());

                beginTest ("Por el socket: una línea enorme cierra la conexión");
                const int big = mcp::connectTo (file);
                const std::string junk (mcp::maxLineBytes + 10000, 'x');
                size_t sent = 0;
                while (sent < junk.size())
                {
                    const auto n = ::write (big, junk.data() + sent, junk.size() - sent);
                    if (n <= 0)
                        break;
                    sent += (size_t) n;
                }
                expect (! mcp::readLine (big, pending, line, 2000), "no responde a una línea enorme");
                ::close (big);
            }
            expect (! file.exists(), "al cerrar se borra el socket");
        }

        beginTest ("Por el socket: escribir cuando el otro lado ya cerró da error, no tumba el proceso");
        {
            // En Linux, sin MSG_NOSIGNAL esto mata el proceso con SIGPIPE (pasa si el agente se va a mitad)
            int pair[2] = { -1, -1 };
            expect (::socketpair (AF_UNIX, SOCK_STREAM, 0, pair) == 0);
            ::close (pair[1]);
            expect (! mcp::writeLine (pair[0], R"({"jsonrpc":"2.0","id":1,"result":{}})"));
            ::close (pair[0]);
        }
    }
};

static McpTests mcpTests;
