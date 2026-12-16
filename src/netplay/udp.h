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

// The address this machine's own traffic toward `toward` leaves from (no packet is sent), 0 when there is none.
uint32_t local_ip_toward(Addr toward);

// Milliseconds on a steady clock.
int64_t now_ms();
// The same steady clock in microseconds: one clock for every process on the machine (the harness compares copies').
int64_t now_us();

} // namespace netplay
