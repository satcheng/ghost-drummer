// ghost-drummer-mcp: servidor MCP por stdio para controlar Ghost Drummer desde un agente (Claude
// Code, Claude Desktop o cualquier cliente MCP). Pasa cada mensaje al plugin abierto en Ableton por
// su socket local; si no hay ninguno abierto, contesta él mismo y las herramientas dicen que hay que
// abrir el plugin.
//
// Uso en Claude Code:  claude mcp add ghost-drummer -- /ruta/a/ghost-drummer-mcp
#include "McpServer.h"
#include "LocalSocket.h"
#include <iostream>
#include <dirent.h>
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

int main()
{
    Offline offline;
    int plugin = -1;
    std::string pending;
    std::string input;
    while (std::getline (std::cin, input))
    {
        const auto line = juce::String::fromUTF8 (input.c_str()).trim();
        if (line.isEmpty())
            continue;

        juce::var message;
        const bool expectsReply = juce::JSON::parse (line, message).wasOk() && message.isObject() && message.hasProperty ("id");

        if (plugin < 0)
            plugin = connectToPlugin();

        juce::String response;
        bool answered = false;
        if (plugin >= 0 && mcp::writeLine (plugin, line))
        {
            // 15 s: el plugin espera como mucho 5 s al hilo de mensajes de Ableton
            answered = ! expectsReply || mcp::readLine (plugin, pending, response, 15000);
            if (! answered)
            {
                ::close (plugin);
                plugin = -1;
                pending.clear();
            }
        }
        if (! answered)
            response = mcp::handle (offline, line);

        if (response.isNotEmpty())
            std::cout << response << std::endl;
    }
    if (plugin >= 0)
        ::close (plugin);
    return 0;
}
