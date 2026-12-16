// Netplay's UDP socket: net_socket.h says what it is.
#include "net_socket.h"

#include <chrono>
#include <cstdio>
#include <cstring>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
using sock_t = SOCKET;
static const sock_t BAD_SOCK = INVALID_SOCKET;
static int last_error() { return WSAGetLastError(); }
static bool would_block(int e) { return e == WSAEWOULDBLOCK || e == WSAECONNRESET || e == WSAEMSGSIZE; }
static void close_sock(sock_t s) { closesocket(s); }
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
using sock_t = int;
static const sock_t BAD_SOCK = -1;
static int last_error() { return errno; }
static bool would_block(int e) { return e == EAGAIN || e == EWOULDBLOCK || e == EINTR || e == ECONNREFUSED; }
static void close_sock(sock_t s) { ::close(s); }
#endif

namespace netplay {

namespace {
#ifdef _WIN32
// Winsock is started once for the program and never stopped: a socket may be opened again for the next match.
bool start_winsock() {
    static bool started = [] {
        WSADATA data;
        return WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    return started;
}
#else
bool start_winsock() { return true; }
#endif

sock_t as_sock(intptr_t s) { return static_cast<sock_t>(s); }
}  // namespace

std::string Address::text() const {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%u.%u.%u.%u:%u", (ip >> 24) & 0xFF, (ip >> 16) & 0xFF, (ip >> 8) & 0xFF, ip & 0xFF,
                  port);
    return buf;
}

bool parse_address(const std::string& text, Address& out) {
    if (!start_winsock()) {
        return false;
    }
    size_t colon = text.rfind(':');
    if (colon == std::string::npos || colon == 0 || colon + 1 >= text.size()) {
        return false;
    }
    std::string host = text.substr(0, colon);
    char* end = nullptr;
    unsigned long port = std::strtoul(text.c_str() + colon + 1, &end, 10);
    if (*end != 0 || port == 0 || port > 65535) {
        return false;
    }
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* found = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &found) != 0 || found == nullptr) {
        return false;
    }
    const sockaddr_in* sa = reinterpret_cast<const sockaddr_in*>(found->ai_addr);
    out.ip = ntohl(sa->sin_addr.s_addr);
    out.port = static_cast<uint16_t>(port);
    freeaddrinfo(found);
    return true;
}

Socket::~Socket() { close(); }

bool Socket::open(uint16_t port) {
    close();
    if (!start_winsock()) {
        error_ = "Winsock would not start";
        return false;
    }
    sock_t s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == BAD_SOCK) {
        error_ = "no socket (error " + std::to_string(last_error()) + ")";
        return false;
    }
#ifdef _WIN32
    u_long nonblocking = 1;
    ioctlsocket(s, FIONBIO, &nonblocking);
    // A datagram to a port nobody listens on makes the next receive fail with WSAECONNRESET on Windows: off.
    BOOL off = FALSE;
    DWORD got = 0;
    WSAIoctl(s, _WSAIOW(IOC_VENDOR, 12) /* SIO_UDP_CONNRESET */, &off, sizeof off, nullptr, 0, &got, nullptr, nullptr);
#else
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
    int big = 1 << 20;
    setsockopt(s, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&big), sizeof big);
    setsockopt(s, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char*>(&big), sizeof big);
    sockaddr_in sa{};
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(INADDR_ANY);
    sa.sin_port = htons(port);
    if (bind(s, reinterpret_cast<const sockaddr*>(&sa), sizeof sa) != 0) {
        error_ = "port " + std::to_string(port) + " is taken or not allowed (error " + std::to_string(last_error()) + ")";
        close_sock(s);
        return false;
    }
    sock_ = static_cast<intptr_t>(s);
    return true;
}

void Socket::close() {
    if (sock_ != -1) {
        close_sock(as_sock(sock_));
        sock_ = -1;
    }
}

bool Socket::is_open() const { return sock_ != -1; }

uint16_t Socket::port() const {
    if (sock_ == -1) {
        return 0;
    }
    sockaddr_in sa{};
    socklen_t len = sizeof sa;
    if (getsockname(as_sock(sock_), reinterpret_cast<sockaddr*>(&sa), &len) != 0) {
        return 0;
    }
    return ntohs(sa.sin_port);
}

bool Socket::send(const Address& to, const void* data, size_t size) {
    if (sock_ == -1 || !to.valid()) {
        return false;
    }
    sockaddr_in sa{};
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(to.ip);
    sa.sin_port = htons(to.port);
    return sendto(as_sock(sock_), static_cast<const char*>(data), static_cast<int>(size), 0,
                  reinterpret_cast<const sockaddr*>(&sa), sizeof sa) == static_cast<int>(size);
}

int Socket::receive(Address& from, void* buf, size_t cap) {
    if (sock_ == -1) {
        return -1;
    }
    for (;;) {
        sockaddr_in sa{};
        socklen_t len = sizeof sa;
        int n = static_cast<int>(
            recvfrom(as_sock(sock_), static_cast<char*>(buf), static_cast<int>(cap), 0, reinterpret_cast<sockaddr*>(&sa), &len));
        if (n >= 0) {
            from.ip = ntohl(sa.sin_addr.s_addr);
            from.port = ntohs(sa.sin_port);
            return n;
        }
        int e = last_error();
#ifdef _WIN32
        // An oversized datagram or a reset from an earlier send: drop it and look at the next one.
        if (e == WSAEMSGSIZE || e == WSAECONNRESET) {
            continue;
        }
#else
        if (e == ECONNREFUSED || e == EINTR) {
            continue;
        }
#endif
        return would_block(e) ? 0 : -1;
    }
}

bool Socket::wait(int ms) {
    if (sock_ == -1) {
        return false;
    }
#ifdef _WIN32
    fd_set readable;
    FD_ZERO(&readable);
    FD_SET(as_sock(sock_), &readable);
    timeval tv{ms / 1000, (ms % 1000) * 1000};
    return select(0, &readable, nullptr, nullptr, &tv) > 0;
#else
    pollfd p{as_sock(sock_), POLLIN, 0};
    return poll(&p, 1, ms) > 0;
#endif
}

uint64_t now_ms() {
    using namespace std::chrono;
    return static_cast<uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

}  // namespace netplay
