#pragma once
#include <juce_core/juce_core.h>
#include <optional>

// Conecta un agente con ghost-drummer-mcp sin abrir la terminal: añade el servidor a la
// configuración del agente, en la carpeta del usuario. Solo agentes con un archivo propio de
// servidores MCP (o uno pequeño de ajustes), para no reescribir archivos de estado grandes.
// Si no se puede (formato que no se entiende, sin permisos), no toca nada y lo dice.
namespace agents
{
enum class Format
{
    McpServersJson, // { "mcpServers": { "<nombre>": { "command": ..., "args": [] } } }
    CodexToml       // [mcp_servers.<nombre>] command = ... args = []
};

struct Agent
{
    const char* name;
    const char* detect;     // carpeta o archivo (desde la carpeta del usuario) que indica que está instalado
    const char* configs[2]; // archivos de configuración posibles; se escriben los que existan (o el primero)
    Format format;
};

const std::vector<Agent>& known();

// Texto de la configuración con el servidor añadido o actualizado, conservando el resto.
// nullopt si el texto actual no se puede leer en ese formato.
std::optional<juce::String> withServer (Format, const juce::String& current, const juce::String& name, const juce::String& command);
bool hasServer (Format, const juce::String& current, const juce::String& name, const juce::String& command);

struct Found
{
    const Agent* agent;
    juce::Array<juce::File> configs;
    bool connected;
};
std::vector<Found> detect (const juce::File& home, const juce::String& name, const juce::String& command);

// Guarda una copia (<archivo>.ghost-drummer-backup) y escribe la configuración nueva
juce::Result connect (const Found&, const juce::String& name, const juce::String& command);
} // namespace agents
