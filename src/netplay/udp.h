// A UDP socket and an internet address, the same on Windows and POSIX: what the hole punch (punch.h) and its STUN client
// (stun.h) work with, and the socket the punch hands on to the netplay core. Written for the
// engine's netplay (docs/netplay.md, Joining without port forwarding).

#pragma once

#include "seal.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace netplay {

// An address and port: an IPv4 one (ip, in host order), or an IPv6 one (ip6, as sent on the network), never both.
struct Addr {
    uint32_t ip = 0;
    uint16_t port = 0;
    std::array<uint8_t, 16> ip6{};
    bool is6() const { return ip6 != std::array<uint8_t, 16>{}; }
    bool set() const { return ip != 0 || is6(); }  // false: "none"
    bool loopback() const;                         // 127.x or ::1
    bool same_host(const Addr& o) const { return ip == o.ip && ip6 == o.ip6; }  // whatever the port
    bool operator==(const Addr& o) const { return same_host(o) && port == o.port; }
    bool operator!=(const Addr& o) const { return !(*this == o); }
};

std::string to_string(Addr a);                     // "a.b.c.d:port" or "[2001:db8::1]:port"
bool parse_addr(std::string_view text, Addr& out); // those two only, no names

// Whether another player's word may have this PC send to `a`: one machine's address, never none, 0.x, a multicast or
// a broadcast one, or an IPv6 one that is neither the internet's (2000::/3) nor a home network's own (fc00::/7). This
// machine's own (loopback) only with `loopback`: a match on one PC.
bool sendable(const Addr& a, bool loopback);
bool private_ip(uint32_t ip);  // none, a home network's, this machine's, link-local or shared_ip
bool shared_ip(uint32_t ip);   // 100.64.0.0/10: what an internet provider gives routers that share one public address

// An address in a packet: 4 or 6 (0: none), its bytes, the port. The Reader is the lobby's or the session's.
void put_addr(std::vector<uint8_t>& b, const Addr& a);
template <class Reader>
Addr read_addr(Reader& r) {
    Addr a;
    const uint8_t family = r.u8();
    if (family == 4) a.ip = r.u32();
    else if (family == 6) for (uint8_t& x : a.ip6) x = r.u8();
    else if (family != 0) r.bad = true;
    if (family) a.port = r.u16();
    return a;
}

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

    // Binds to every local IPv4 address at `port` (0: the system picks one).
    bool open(uint16_t port = 0);
    // Beside it, the same socket's IPv6 half: a second native one, bound to `at`, one of this PC's own addresses, so
    // that what it sends keeps coming from there (a PC changes the address it prefers about once a day, and the other
    // players know this one). at.port 0: the IPv4 half's port, or any when that is taken. send_to and recv_from then
    // take either kind of address. False when the PC has no IPv6; the IPv4 half works on all the same.
    bool open6(Addr at);
    Addr local_addr6() const;  // where open6 bound it; none without it
    bool is_open() const;
    void close();

    bool send_to(Addr to, const void* data, size_t size);
    // Waits up to timeout_ms (0: only what has already come) for one datagram. Returns its size, 0 when nothing came,
    // -1 on an error. A datagram larger than `cap` is cut. ICMP "port unreachable" (an error on Windows) reads as
    // nothing came: a probe sent where nobody listens must not end the punch.
    int recv_from(void* buf, size_t cap, Addr& from, int timeout_ms);
    // From here on every datagram goes out sealed under `key` (seal.h), and only ones sealed under it, each once, come
    // in: recv_from drops the rest, as if nothing came. Those in_clear picks, by what they hold, go and come as they
    // are. Until close(); a socket moved from takes its key along. (A room by code: room_code.h.)
    void seal(const SealKey& key, bool (*in_clear)(const uint8_t* p, size_t n));
    SealKey seal_key() const;  // no_seal without one

    // From here on the socket sends only to `to` and takes datagrams only from it (send/recv on the native handle).
    bool connect(Addr to);
    bool send(const void* data, size_t size); // to the address connect()ed to, never sealed
    Addr local_addr() const;

    // The native handle (a SOCKET on Windows, an fd elsewhere), given up: the caller closes it.
    intptr_t release();
    intptr_t native() const { return fd_; }

private:
    // The datagrams as they are on the network.
    bool put(Addr to, const void* data, size_t size);
    int get(void* buf, size_t cap, Addr& from, int timeout_ms);

    intptr_t fd_ = -1;
    intptr_t fd6_ = -1;
    std::shared_ptr<PacketSeal> seal_;
    bool six_first_ = false;  // recv_from takes turns when both halves have something
    bool deaf6_ = false;      // the IPv6 half failed (its address is gone): no longer read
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
// The same for IPv6: the address (port 0) this machine's traffic to the internet leaves from, none without IPv6.
Addr local_ip6();

// Milliseconds on a steady clock.
int64_t now_ms();
// The same steady clock in microseconds: one clock for every process on the machine (the harness compares copies').
int64_t now_us();

} // namespace netplay
