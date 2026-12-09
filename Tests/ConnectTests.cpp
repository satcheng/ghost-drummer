#include "connect/AgentConfig.h"

class ConnectTests : public juce::UnitTest
{
public:
    ConnectTests() : juce::UnitTest ("Conectar agentes", "deGuevara") {}

    void runTest() override
    {
        const juce::String name ("ghost-drummer");
        const juce::String cmd ("/Users/x/Library/Application Support/Ghost Drummer/bin/ghost-drummer-mcp");
        using agents::Format;

        beginTest ("JSON: añade el servidor y conserva lo demás");
        {
            const auto before = juce::String::fromUTF8 (R"({ "theme": "dark", "count": 3, "ratio": 0.25, "flag": true,
                "path": "/Users/x/Programación",
                "mcpServers": { "other": { "command": "other-mcp", "args": ["-v"] } } })");
            const auto after = agents::withServer (Format::McpServersJson, before, name, cmd);
            expect (after.has_value());
            juce::var root;
            expect (juce::JSON::parse (*after, root).wasOk());
            expectEquals (root["theme"].toString(), juce::String ("dark"));
            expectEquals ((int) root["count"], 3);
            expectEquals ((double) root["ratio"], 0.25);
            expect ((bool) root["flag"]);
            expectEquals (root["path"].toString(), juce::String::fromUTF8 ("/Users/x/Programaci\xc3\xb3n"));
            expectEquals (root["mcpServers"]["other"]["command"].toString(), juce::String ("other-mcp"));
            expectEquals (root["mcpServers"]["ghost-drummer"]["command"].toString(), cmd);
            expect (agents::hasServer (Format::McpServersJson, *after, name, cmd));
            expect (! agents::hasServer (Format::McpServersJson, before, name, cmd));
            // Otra vez: lo deja igual, sin duplicar
            expectEquals (*agents::withServer (Format::McpServersJson, *after, name, cmd), *after);
        }

        beginTest ("JSON: archivo vacío o sin mcpServers");
        {
            for (const juce::String& before : { juce::String(), juce::String ("{}"), juce::String ("{ \"a\": 1 }") })
            {
                const auto after = agents::withServer (Format::McpServersJson, before, name, cmd);
                expect (after.has_value() && agents::hasServer (Format::McpServersJson, *after, name, cmd));
            }
        }

        beginTest ("JSON: si no lo entiende, no lo toca");
        {
            expect (! agents::withServer (Format::McpServersJson, "{ // comentario\n \"a\": 1 }", name, cmd).has_value());
            expect (! agents::withServer (Format::McpServersJson, "[1, 2]", name, cmd).has_value());
        }

        beginTest ("TOML de Codex: añade la tabla y conserva lo demás");
        {
            const juce::String before ("model = \"gpt\"\n\n[tui]\nalt = true\n\n[projects.\"/Users/x/app\"]\ntrust_level = \"trusted\"\n");
            const auto after = agents::withServer (Format::CodexToml, before, name, cmd);
            expect (after->startsWith (before));
            expect (after->contains ("[mcp_servers.ghost-drummer]\ncommand = \"" + cmd + "\"\nargs = []\n"));
            expect (agents::hasServer (Format::CodexToml, *after, name, cmd));
            expect (! agents::hasServer (Format::CodexToml, before, name, cmd));
            expectEquals (*agents::withServer (Format::CodexToml, *after, name, cmd), *after);
        }

        beginTest ("TOML de Codex: sustituye una entrada anterior sin tocar las tablas siguientes");
        {
            const juce::String before ("[mcp_servers.ghost-drummer]\ncommand = \"/old/path\"\n\n[mcp_servers.other]\ncommand = \"x\"\n");
            const auto after = agents::withServer (Format::CodexToml, before, name, cmd);
            expect (! after->contains ("/old/path"));
            expect (after->contains ("[mcp_servers.other]\ncommand = \"x\""));
            expectEquals (after->indexOf ("[mcp_servers.ghost-drummer]"), after->lastIndexOf ("[mcp_servers.ghost-drummer]"));
        }

        beginTest ("Detecta los agentes instalados y escribe con copia de seguridad");
        {
            const auto home = juce::File::createTempFile ("gd-home");
            home.createDirectory();
            home.getChildFile (".codex").createDirectory();
            const auto codexBefore = juce::String::fromUTF8 ("# Programación\n[tui]\nalt = true\n");
            home.getChildFile (".codex/config.toml").replaceWithText (codexBefore, false, false, "\n");
            home.getChildFile ("Library/Application Support/Claude").createDirectory();
            const auto claudeFile = home.getChildFile ("Library/Application Support/Claude/claude_desktop_config.json");
            claudeFile.replaceWithText (juce::String::fromUTF8 ("{ \"folder\": \"/Users/x/Programación\" }"), false, false, "\n");
            home.getChildFile (".gemini/antigravity").createDirectory();
            home.getChildFile (".gemini/antigravity/mcp_config.json").replaceWithText ("");

            auto found = agents::detect (home, name, cmd);
            expectEquals ((int) found.size(), 3);
            for (const auto& f : found)
            {
                expect (! f.connected);
                expect (agents::connect (f, name, cmd).wasOk());
            }
            // Antigravity: escribe el archivo que ya existía, no crea el otro
            expect (! home.getChildFile (".gemini/config/mcp_config.json").exists());
            expectEquals (home.getChildFile (".codex/config.toml.ghost-drummer-backup").loadFileAsString(), codexBefore);
            expect (home.getChildFile (".codex/config.toml").loadFileAsString().startsWith (codexBefore));
            // Los acentos pasan por el disco sin estropearse
            juce::var claude;
            expect (juce::JSON::parse (claudeFile.loadFileAsString(), claude).wasOk());
            expectEquals (claude["folder"].toString(), juce::String::fromUTF8 ("/Users/x/Programación"));
            expect (! home.getChildFile (".codex/config.toml").loadFileAsString().contains ("\r"));
            for (const auto& f : agents::detect (home, name, cmd))
                expect (f.connected);

            // Un JSON que no entiende: no lo cambia
            home.getChildFile (".cursor").createDirectory();
            const juce::String broken ("{ // mine\n}");
            home.getChildFile (".cursor/mcp.json").replaceWithText (broken, false, false, "\n");
            for (const auto& f : agents::detect (home, name, cmd))
                if (juce::String (f.agent->name) == "Cursor")
                    expect (agents::connect (f, name, cmd).failed());
            expectEquals (home.getChildFile (".cursor/mcp.json").loadFileAsString(), broken);
            home.deleteRecursively();
        }
    }
};

static ConnectTests connectTests;
