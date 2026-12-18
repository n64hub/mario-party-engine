// A UDP socket and an IPv4 address, the same on Windows and POSIX: what the hole punch (punch.h) and its STUN client
// (stun.h) work with, and the socket the punch hands on to the netplay core, connected to the peer. Written for the
// engine's netplay (docs/netplay.md, Joining without port forwarding).

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace netplay {

// An IPv4 address and port, both in host order. ip 0 is "none".
struct Addr {
    uint32_t ip = 0;
    uint16_t port = 0;
    bool operator==(const Addr& o) const { return ip == o.ip && port == o.port; }
    bool operator!=(const Addr& o) const { return !(*this == o); }
};

std::string to_string(Addr a);                     // "a.b.c.d:port"
bool parse_addr(std::string_view text, Addr& out); // "a.b.c.d:port" only, no names
// A name or dotted address, looked up for IPv4.
bool resolve(const char* host, uint16_t port, Addr& out);

class UdpSocket {
public:
    UdpSocket() = default;
    ~UdpSocket();
    UdpSocket(UdpSocket&& o) noexcept;
    UdpSocket& operator=(UdpSocket&& o) noexcept;
    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;

    // Binds to every local address at `port` (0: the system picks one).
    bool open(uint16_t port = 0);
    bool is_open() const;
    void close();

    bool send_to(Addr to, const void* data, size_t size);
    // Waits up to timeout_ms (0: only what has already come) for one datagram. Returns its size, 0 when nothing came,
    // -1 on an error. A datagram larger than `cap` is cut. ICMP "port unreachable" (an error on Windows) reads as
    // nothing came: a probe sent where nobody listens must not end the punch.
    int recv_from(void* buf, size_t cap, Addr& from, int timeout_ms);
    // From here on the socket sends only to `to` and takes datagrams only from it (send/recv on the native handle).
    bool connect(Addr to);
    bool send(const void* data, size_t size); // to the address connect()ed to
    Addr local_addr() const;

    // The native handle (a SOCKET on Windows, an fd elsewhere), given up: the caller closes it.
    intptr_t release();
    intptr_t native() const { return fd_; }

private:
    intptr_t fd_ = -1;
};

// A TCP connection: plain HTTP to the home router for its port forwarding (upnp.h), nothing else. Blocking, each call
// with its own time limit.
class TcpStream {
public:
    TcpStream() = default;
    ~TcpStream();
    TcpStream(TcpStream&& o) noexcept;
    TcpStream& operator=(TcpStream&& o) noexcept;
    TcpStream(const TcpStream&) = delete;
    TcpStream& operator=(const TcpStream&) = delete;

    bool connect(Addr to, int timeout_ms);
    bool send_all(const void* data, size_t size);
    // Waits up to timeout_ms for bytes: their count, 0 when the other side has closed, -1 on an error or no bytes in
    // time.
    int recv(void* buf, size_t cap, int timeout_ms);
    void close();

private:
    friend class TcpListener;
    intptr_t fd_ = -1;
};

// A listening TCP socket on 127.0.0.1 (a test's stand-in router).
class TcpListener {
public:
    TcpListener() = default;
    ~TcpListener();
    TcpListener(const TcpListener&) = delete;
    TcpListener& operator=(const TcpListener&) = delete;

    bool open(uint16_t port = 0);  // 0: the system picks one
    uint16_t port() const;
    // Waits up to timeout_ms for a connection; false when none came.
    bool accept(TcpStream& out, int timeout_ms);
    void close();

private:
    intptr_t fd_ = -1;
};

// The address this machine's own traffic toward `toward` leaves from (no packet is sent), 0 when there is none.
uint32_t local_ip_toward(Addr toward);

// Milliseconds on a steady clock.
int64_t now_ms();
// The same steady clock in microseconds: one clock for every process on the machine (the harness compares copies').
int64_t now_us();

} // namespace netplay
