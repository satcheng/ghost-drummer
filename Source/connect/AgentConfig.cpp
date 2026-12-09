#include "AgentConfig.h"

namespace agents
{
const std::vector<Agent>& known()
{
    // Rutas comprobadas en la documentación de cada agente (diciembre de 2026).
    // Claude Code no está: guarda los servidores en ~/.claude.json, su archivo de estado, que
    // reescribe mientras funciona. Puede añadirse él mismo con el texto copiado.
    static const std::vector<Agent> list {
        { "Claude Desktop", "Library/Application Support/Claude",
          { "Library/Application Support/Claude/claude_desktop_config.json", nullptr }, Format::McpServersJson },
        { "Codex", ".codex", { ".codex/config.toml", nullptr }, Format::CodexToml },
        { "Cursor", ".cursor", { ".cursor/mcp.json", nullptr }, Format::McpServersJson },
        { "Windsurf", ".codeium/windsurf", { ".codeium/windsurf/mcp_config.json", nullptr }, Format::McpServersJson },
        { "Gemini CLI", ".gemini/settings.json", { ".gemini/settings.json", nullptr }, Format::McpServersJson },
        // Las versiones nuevas leen config/; las anteriores, antigravity/
        { "Antigravity", ".gemini/antigravity",
          { ".gemini/config/mcp_config.json", ".gemini/antigravity/mcp_config.json" }, Format::McpServersJson },
    };
    return list;
}

namespace
{
juce::String tomlString (const juce::String& s)
{
    return "\"" + s.replace ("\\", "\\\\").replace ("\"", "\\\"") + "\"";
}

bool isHeaderFor (const juce::String& line, const juce::String& name)
{
    const auto t = line.trim();
    return t == "[mcp_servers." + name + "]" || t == "[mcp_servers.\"" + name + "\"]";
}

// Líneas de la tabla del servidor: [primera, fin). primera = -1 si no está.
std::pair<int, int> tomlBlock (const juce::StringArray& lines, const juce::String& name)
{
    for (int i = 0; i < lines.size(); ++i)
        if (isHeaderFor (lines[i], name))
        {
            int end = i + 1;
            while (end < lines.size() && ! lines[end].trimStart().startsWith ("["))
                ++end;
            return { i, end };
        }
    return { -1, -1 };
}

juce::DynamicObject* servers (juce::var& root)
{
    auto* obj = root.getDynamicObject();
    if (obj == nullptr)
        return nullptr;
    if (! obj->hasProperty ("mcpServers"))
        obj->setProperty ("mcpServers", new juce::DynamicObject());
    return obj->getProperty ("mcpServers").getDynamicObject();
}

std::optional<juce::var> parseJson (const juce::String& text)
{
    if (text.trim().isEmpty())
        return juce::var (new juce::DynamicObject());
    juce::var root;
    if (juce::JSON::parse (text, root).failed() || root.getDynamicObject() == nullptr)
        return std::nullopt;
    return root;
}
} // namespace

std::optional<juce::String> withServer (Format format, const juce::String& current, const juce::String& name, const juce::String& command)
{
    if (format == Format::CodexToml)
    {
        auto lines = juce::StringArray::fromLines (current);
        if (const auto [first, end] = tomlBlock (lines, name); first >= 0)
            lines.removeRange (first, end - first);
        while (! lines.isEmpty() && lines[lines.size() - 1].trim().isEmpty())
            lines.remove (lines.size() - 1);
        if (! lines.isEmpty())
            lines.add ({});
        lines.add ("[mcp_servers." + name + "]");
        lines.add ("command = " + tomlString (command));
        lines.add ("args = []");
        return lines.joinIntoString ("\n") + "\n";
    }

    auto root = parseJson (current);
    if (! root)
        return std::nullopt;
    auto* list = servers (*root);
    if (list == nullptr)
        return std::nullopt;
    auto* entry = new juce::DynamicObject();
    entry->setProperty ("command", command);
    entry->setProperty ("args", juce::Array<juce::var>());
    list->setProperty (name, entry);
    return juce::JSON::toString (*root, juce::JSON::FormatOptions{}) + "\n";
}

bool hasServer (Format format, const juce::String& current, const juce::String& name, const juce::String& command)
{
    if (format == Format::CodexToml)
    {
        const auto lines = juce::StringArray::fromLines (current);
        const auto [first, end] = tomlBlock (lines, name);
        for (int i = first + 1; first >= 0 && i < end; ++i)
            if (lines[i].removeCharacters (" \t") == "command=" + tomlString (command).removeCharacters (" \t"))
                return true;
        return false;
    }
    const auto root = parseJson (current);
    if (! root)
        return false;
    const auto entry = (*root)["mcpServers"][juce::Identifier (name)];
    return entry["command"].toString() == command;
}

std::vector<Found> detect (const juce::File& home, const juce::String& name, const juce::String& command)
{
    std::vector<Found> found;
    for (const auto& a : known())
    {
        if (! home.getChildFile (a.detect).exists())
            continue;
        Found f { &a, {}, true };
        for (const char* c : a.configs)
            if (c != nullptr && home.getChildFile (c).existsAsFile())
                f.configs.add (home.getChildFile (c));
        if (f.configs.isEmpty())
            f.configs.add (home.getChildFile (a.configs[0]));
        for (const auto& file : f.configs)
            f.connected = f.connected && hasServer (a.format, file.loadFileAsString(), name, command);
        found.push_back (f);
    }
    return found;
}

juce::Result connect (const Found& f, const juce::String& name, const juce::String& command)
{
    // Primero se comprueba que se entienden todos los archivos: o se cambian todos, o ninguno
    juce::StringArray updated;
    for (const auto& file : f.configs)
    {
        const auto text = withServer (f.agent->format, file.existsAsFile() ? file.loadFileAsString() : juce::String(), name, command);
        if (! text)
            return juce::Result::fail (file.getFullPathName() + " is not valid JSON");
        updated.add (*text);
    }
    for (int i = 0; i < f.configs.size(); ++i)
    {
        const auto& file = f.configs.getReference (i);
        if (file.existsAsFile() && file.getSize() > 0
            && ! file.copyFileTo (file.getSiblingFile (file.getFileName() + ".ghost-drummer-backup")))
            return juce::Result::fail ("can't back up " + file.getFullPathName());
        if (! file.getParentDirectory().createDirectory() || ! file.replaceWithText (updated[i], false, false, "\n"))
            return juce::Result::fail ("can't write " + file.getFullPathName());
    }
    return juce::Result::ok();
}
} // namespace agents
