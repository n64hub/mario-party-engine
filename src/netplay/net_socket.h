// Netplay's UDP socket, the same on Windows (Winsock) and Linux (POSIX): non-blocking, with a wait for a packet that
// gives up after a few milliseconds, so the lockstep can wait in short steps and keep the window answering.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace netplay {

// An IPv4 address and port, both in host order.
struct Address {
    uint32_t ip = 0;
    uint16_t port = 0;
    bool operator==(const Address& o) const { return ip == o.ip && port == o.port; }
    bool operator!=(const Address& o) const { return !(*this == o); }
    bool valid() const { return port != 0; }
    std::string text() const;
};

// "host:port" (a name or a dotted address) to an address. False when it isn't one or the name doesn't resolve.
bool parse_address(const std::string& text, Address& out);

class Socket {
public:
    Socket() = default;
    ~Socket();
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;

    // Binds to the port on every interface (0: one the system picks). False with error() set when it can't.
    bool open(uint16_t port);
    void close();
    bool is_open() const;
    // The port it is bound to.
    uint16_t port() const;

    // Sends one datagram. False when the system refused it (a full buffer drops it, like the network can).
    bool send(const Address& to, const void* data, size_t size);
    // One waiting datagram into buf: its size, 0 when none is waiting, -1 on an error.
    int receive(Address& from, void* buf, size_t cap);
    // Waits until a datagram is waiting or ms have passed. True when one is waiting.
    bool wait(int ms);

    const std::string& error() const { return error_; }

private:
    intptr_t sock_ = -1;
    std::string error_;
};

// Milliseconds from a steady clock.
uint64_t now_ms();

}  // namespace netplay
