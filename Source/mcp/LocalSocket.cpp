#include "LocalSocket.h"
#include "McpServer.h"
#include <cerrno>
#include <cstring>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace mcp
{
namespace
{
bool makeAddress (const juce::File& f, sockaddr_un& addr)
{
    const auto path = f.getFullPathName().toStdString();
    std::memset (&addr, 0, sizeof (addr));
    addr.sun_family = AF_UNIX;
    if (path.size() >= sizeof (addr.sun_path))
        return false; // la ruta no cabe (pasa con nombres de usuario muy largos)
    std::memcpy (addr.sun_path, path.c_str(), path.size() + 1);
    return true;
}

void noSigPipe (int fd)
{
   #ifdef SO_NOSIGPIPE
    int on = 1;
    setsockopt (fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof (on));
   #else
    juce::ignoreUnused (fd);
   #endif
}
} // namespace

juce::File socketDirectory()
{
    auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    base = base.getChildFile ("Application Support"); // en macOS lo anterior es ~/Library
   #endif
    auto dir = base.getChildFile ("Ghost Drummer").getChildFile ("mcp");
    dir.createDirectory();
    ::chmod (dir.getFullPathName().toRawUTF8(), 0700);
    return dir;
}

Server::Server (control::Controls& c, juce::File socketFile)
    : juce::Thread ("Ghost Drummer MCP"), controls (c), file (std::move (socketFile))
{
    startThread();
}

Server::~Server()
{
    stopThread (6000); // una llamada en curso espera como mucho lo que tarda el puente
}

void Server::run()
{
    sockaddr_un addr;
    if (! makeAddress (file, addr))
        return;
    const int fd = ::socket (AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0)
        return;
    ::unlink (addr.sun_path);
    if (::bind (fd, (sockaddr*) &addr, sizeof (addr)) != 0 || ::chmod (addr.sun_path, 0600) != 0 || ::listen (fd, 4) != 0)
    {
        ::close (fd);
        return;
    }
    listening = true;

    while (! threadShouldExit())
    {
        pollfd p { fd, POLLIN, 0 };
        if (::poll (&p, 1, 200) <= 0)
            continue;
        const int client = ::accept (fd, nullptr, nullptr);
        if (client < 0)
            continue;
        uid_t uid = 0;
        gid_t gid = 0;
        if (::getpeereid (client, &uid, &gid) == 0 && uid == ::getuid()) // solo procesos de este usuario
        {
            noSigPipe (client);
            connected = true;
            serve (client);
            connected = false;
        }
        ::close (client);
    }

    listening = false;
    ::close (fd);
    ::unlink (addr.sun_path);
}

void Server::serve (int client)
{
    std::string buffer;
    while (! threadShouldExit())
    {
        pollfd p { client, POLLIN, 0 };
        const int ready = ::poll (&p, 1, 200);
        if (ready < 0 && errno != EINTR)
            return;
        if (ready <= 0)
            continue;
        char chunk[4096];
        const auto n = ::read (client, chunk, sizeof (chunk));
        if (n <= 0)
            return; // el agente se ha ido
        buffer.append (chunk, (size_t) n);

        for (auto nl = buffer.find ('\n'); nl != std::string::npos; nl = buffer.find ('\n'))
        {
            const auto line = juce::String::fromUTF8 (buffer.data(), (int) nl).trimEnd();
            buffer.erase (0, nl + 1);
            if (line.isEmpty())
                continue;
            const auto response = handle (controls, line);
            if (response.isNotEmpty() && ! writeLine (client, response))
                return;
        }
        if (buffer.size() > maxLineBytes)
            return; // una línea enorme: no se guarda en memoria
    }
}

int connectTo (const juce::File& socketFile)
{
    sockaddr_un addr;
    if (! makeAddress (socketFile, addr))
        return -1;
    const int fd = ::socket (AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;
    if (::connect (fd, (sockaddr*) &addr, sizeof (addr)) != 0)
    {
        const int why = errno; // close() puede cambiarlo: quien llama mira ECONNREFUSED
        ::close (fd);
        errno = why;
        return -1;
    }
    noSigPipe (fd);
    return fd;
}

bool writeLine (int fd, const juce::String& line)
{
    const auto data = line.toStdString() + "\n";
    size_t sent = 0;
    while (sent < data.size())
    {
        const auto n = ::write (fd, data.data() + sent, data.size() - sent);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return false;
        sent += (size_t) n;
    }
    return true;
}

bool readLine (int fd, std::string& buffer, juce::String& line, int timeoutMs)
{
    const auto start = juce::Time::getMillisecondCounter();
    for (;;)
    {
        if (const auto nl = buffer.find ('\n'); nl != std::string::npos)
        {
            line = juce::String::fromUTF8 (buffer.data(), (int) nl).trimEnd();
            buffer.erase (0, nl + 1);
            return true;
        }
        if (buffer.size() > maxLineBytes)
            return false;
        const int left = timeoutMs - (int) (juce::Time::getMillisecondCounter() - start);
        if (left <= 0)
            return false;
        pollfd p { fd, POLLIN, 0 };
        const int ready = ::poll (&p, 1, left);
        if (ready < 0 && errno == EINTR)
            continue;
        if (ready <= 0)
            return false;
        char chunk[4096];
        const auto n = ::read (fd, chunk, sizeof (chunk));
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return false;
        buffer.append (chunk, (size_t) n);
    }
}
} // namespace mcp
