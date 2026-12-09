// ghost-drummer-mcp: servidor MCP por stdio para controlar Ghost Drummer desde cualquier
// agente o cliente MCP. Pasa cada mensaje al plugin abierto en Ableton por
// su socket local; si no hay ninguno abierto, contesta él mismo y las herramientas dicen que hay que
// abrir el plugin.
//
// Se registra en el agente como servidor stdio sin argumentos (ver README).
#include "McpServer.h"
#include "LocalSocket.h"
#include <iostream>
#include <dirent.h>
#include <poll.h>
#include <sys/stat.h>
#include <unistd.h>

namespace
{
// Sin plugin abierto: las herramientas contestan con un error que entiende el agente
struct Offline : control::Controls
{
    static juce::String why() { return "Ghost Drummer is not open: open it on a MIDI track in Ableton (or reopen the project) and try again."; }
    juce::var describeSong() override
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("error", why());
        return juce::var (o);
    }
    juce::String setStyle (const juce::String&) override { return why(); }
    juce::String setGlobal (const juce::String&, double) override { return why(); }
    juce::String setSection (int, const juce::String&, double) override { return why(); }
    juce::String newVariation() override { return why(); }
    juce::var editRange (const juce::String&, const juce::String&, const juce::String&, double) override { return describeSong(); }
    juce::String removeEdit (int) override { return why(); }
    juce::var setStructure (const juce::var&) override { return describeSong(); }
    juce::String useDetectedStructure() override { return why(); }
    juce::var setPart (const juce::String&, const juce::String&, const juce::String&) override { return describeSong(); }
    juce::var setPattern (const juce::String&, const juce::var&) override { return describeSong(); }
    juce::String removePattern (const juce::String&) override { return why(); }
};

// El plugin abierto más reciente. Los sockets que ya no responden (Ableton se cerró de golpe) se borran.
int connectToPlugin()
{
    // Los sockets no son ficheros normales y File::findChildFiles no los ve: se lista a mano
    juce::Array<juce::File> sockets;
    const auto dir = mcp::socketDirectory();
    if (DIR* d = ::opendir (dir.getFullPathName().toRawUTF8()))
    {
        while (auto* entry = ::readdir (d))
        {
            const auto name = juce::String::fromUTF8 (entry->d_name);
            struct stat st;
            const auto f = dir.getChildFile (name);
            if (name.endsWith (".sock") && ::lstat (f.getFullPathName().toRawUTF8(), &st) == 0 && S_ISSOCK (st.st_mode))
                sockets.add (f);
        }
        ::closedir (d);
    }
    std::sort (sockets.begin(), sockets.end(), [] (const juce::File& a, const juce::File& b)
               { return a.getLastModificationTime() > b.getLastModificationTime(); });
    for (auto& f : sockets)
    {
        const int fd = mcp::connectTo (f);
        if (fd >= 0)
            return fd;
        if (errno == ECONNREFUSED)
            f.deleteFile();
    }
    return -1;
}
} // namespace

// Pasa un mensaje del agente al plugin y devuelve su respuesta; sin plugin, responde el propio relé
static juce::String relay (int& plugin, std::string& pending, const juce::String& line, control::Controls& offline)
{
    juce::var message;
    const bool expectsReply = juce::JSON::parse (line, message).wasOk() && message.isObject() && message.hasProperty ("id");

    if (plugin < 0)
        plugin = connectToPlugin();

    if (plugin >= 0 && mcp::writeLine (plugin, line))
    {
        // 15 s: el plugin espera como mucho 5 s al hilo de mensajes de Ableton
        juce::String response;
        if (! expectsReply || mcp::readLine (plugin, pending, response, 15000))
            return response;
    }
    if (plugin >= 0)
    {
        ::close (plugin);
        plugin = -1;
        pending.clear();
    }
    return mcp::handle (offline, line);
}

int main()
{
    Offline offline;
    int plugin = connectToPlugin(); // conectado desde el principio: el panel del plugin lo muestra
    std::string pending, input;

    for (;;)
    {
        // Mientras el agente no pide nada: cada segundo busca el plugin si no está conectado, y
        // nota si se cierra (el plugin solo escribe para responder, así que cualquier lectura aquí es el cierre)
        pollfd fds[2] = { { STDIN_FILENO, POLLIN, 0 }, { plugin, POLLIN, 0 } };
        const int ready = ::poll (fds, plugin >= 0 ? 2 : 1, 1000);
        if (ready < 0 && errno != EINTR)
            break;

        if (plugin >= 0 && (fds[1].revents & (POLLIN | POLLHUP | POLLERR)) != 0)
        {
            ::close (plugin);
            plugin = -1;
            pending.clear();
        }
        if (plugin < 0 && (fds[0].revents & POLLIN) == 0)
            plugin = connectToPlugin();

        if ((fds[0].revents & (POLLIN | POLLHUP)) == 0)
            continue;
        char chunk[4096];
        const auto n = ::read (STDIN_FILENO, chunk, sizeof (chunk));
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            break; // el agente ha cerrado
        input.append (chunk, (size_t) n);

        for (auto nl = input.find ('\n'); nl != std::string::npos; nl = input.find ('\n'))
        {
            const auto line = juce::String::fromUTF8 (input.data(), (int) nl).trim();
            input.erase (0, nl + 1);
            if (line.isEmpty())
                continue;
            const auto response = relay (plugin, pending, line, offline);
            if (response.isNotEmpty())
                std::cout << response << std::endl;
        }
        if (input.size() > mcp::maxLineBytes)
            input.clear();
    }
    if (plugin >= 0)
        ::close (plugin);
    return 0;
}
