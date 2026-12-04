#pragma once
#include "control/Controls.h"
#include <atomic>

// Conexión entre el plugin y ghost-drummer-mcp: un socket Unix en una carpeta del usuario con permisos
// 0700, el socket con 0600 y, además, solo se atiende a procesos del mismo usuario. Por él viajan
// mensajes MCP, uno por línea; el plugin los responde con mcp::handle.
namespace mcp
{
// ~/Library/Application Support/Ghost Drummer/mcp (la crea con 0700)
juce::File socketDirectory();

// Una línea no puede pasar de esto: lo que sobra cierra la conexión
inline constexpr size_t maxLineBytes = 1 << 20;

// Hilo del plugin que escucha en el socket. Atiende a un agente a la vez. Al destruirse deja de
// escuchar, cierra la conexión y borra el socket.
class Server : private juce::Thread
{
public:
    Server (control::Controls& controls, juce::File socketFile);
    ~Server() override;

    bool isListening() const { return listening.load(); }
    bool isConnected() const { return connected.load(); }
    juce::File getSocketFile() const { return file; }

private:
    void run() override;
    void serve (int client);

    control::Controls& controls;
    juce::File file;
    std::atomic<bool> listening { false }, connected { false };
};

// Para ghost-drummer-mcp y los tests: conecta con el socket; devuelve el descriptor o -1
int connectTo (const juce::File& socketFile);

// Escribe la línea entera (añade el salto); false si la conexión se cortó
bool writeLine (int fd, const juce::String& line);

// ghost-drummer-mcp: lee una línea (sin el salto) esperando como mucho timeoutMs; false si se cortó,
// tardó o era enorme. buffer guarda lo leído de más para la siguiente.
bool readLine (int fd, std::string& buffer, juce::String& line, int timeoutMs);
} // namespace mcp
