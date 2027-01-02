// udp.h says what this is.

#include "udp.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#ifdef _MSC_VER
#pragma comment(lib, "ws2_32.lib")
#endif
using sock_t = SOCKET;
static const intptr_t kNoSocket = (intptr_t)INVALID_SOCKET;
static void close_native(intptr_t fd) { closesocket((SOCKET)fd); }
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cerrno>
#include <fcntl.h>
using sock_t = int;
static const intptr_t kNoSocket = -1;
static void close_native(intptr_t fd) { ::close((int)fd); }
#endif

namespace netplay {

namespace {

bool net_ready() {
#ifdef _WIN32
    static const bool ok = [] {
        WSADATA wsa;
        return WSAStartup(MAKEWORD(2, 2), &wsa) == 0;
    }();
    return ok;
#else
    return true;
#endif
}

sockaddr_in to_sockaddr(Addr a) {
    sockaddr_in sa{};
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(a.ip);
    sa.sin_port = htons(a.port);
    return sa;
}

Addr from_sockaddr(const sockaddr_in& sa) { return Addr{ntohl(sa.sin_addr.s_addr), ntohs(sa.sin_port)}; }

sockaddr_in6 to_sockaddr6(const Addr& a) {
    sockaddr_in6 sa{};
    sa.sin6_family = AF_INET6;
    memcpy(&sa.sin6_addr, a.ip6.data(), 16);
    sa.sin6_port = htons(a.port);
    return sa;
}

Addr from_sockaddr(const sockaddr_in6& sa) {
    Addr a;
    memcpy(a.ip6.data(), &sa.sin6_addr, 16);
    a.port = ntohs(sa.sin6_port);
    return a;
}

} // namespace

bool Addr::loopback() const {
    static constexpr std::array<uint8_t, 16> one{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1};
    return ip >> 24 == 127 || ip6 == one;
}

bool shared_ip(uint32_t ip) { return ip >> 22 == (100u << 2 | 1u); }

bool private_ip(uint32_t ip) {
    uint8_t a = uint8_t(ip >> 24), b = uint8_t(ip >> 16);
    return ip == 0 || a == 10 || a == 127 || (a == 172 && b >= 16 && b < 32) || (a == 192 && b == 168) ||
           shared_ip(ip) || (a == 169 && b == 254);
}

bool sendable(const Addr& a, bool loopback) {
    if (a.port == 0 || !a.set()) return false;
    if (a.loopback()) return loopback;
    if (a.is6()) return (a.ip6[0] & 0xE0) == 0x20 || (a.ip6[0] & 0xFE) == 0xFC;
    const uint32_t top = a.ip >> 24;
    return top != 0 && top < 224;
}

void put_addr(std::vector<uint8_t>& b, const Addr& a) {
    if (!a.set()) {
        b.push_back(0);
        return;
    }
    b.push_back(a.is6() ? 6 : 4);
    if (a.is6()) b.insert(b.end(), a.ip6.begin(), a.ip6.end());
    else for (int i = 0; i < 4; i++) b.push_back(uint8_t(a.ip >> (8 * i)));
    b.push_back(uint8_t(a.port));
    b.push_back(uint8_t(a.port >> 8));
}

std::string to_string(Addr a) {
    char buf[64];
    if (a.is6()) {
        char ip[INET6_ADDRSTRLEN] = "?";
        net_ready();
        inet_ntop(AF_INET6, a.ip6.data(), ip, sizeof ip);
        snprintf(buf, sizeof buf, "[%s]:%u", ip, a.port);
        return buf;
    }
    snprintf(buf, sizeof buf, "%u.%u.%u.%u:%u", (a.ip >> 24) & 255, (a.ip >> 16) & 255, (a.ip >> 8) & 255, a.ip & 255,
             a.port);
    return buf;
}

// "[2001:db8::1]:port". An IPv4 address in IPv6 clothes (::ffff:1.2.3.4) is refused: it has a form of its own.
static bool parse_addr6(std::string_view text, Addr& out) {
    size_t close = text.find("]:");
    if (close == std::string_view::npos || close > INET6_ADDRSTRLEN) return false;
    Addr a;
    if (!net_ready() || inet_pton(AF_INET6, std::string(text.substr(1, close - 1)).c_str(), a.ip6.data()) != 1)
        return false;
    static constexpr uint8_t mapped[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF};
    if (!a.is6() || memcmp(a.ip6.data(), mapped, sizeof mapped) == 0) return false;
    std::string_view port = text.substr(close + 2);
    if (port.empty() || port.size() > 5) return false;
    uint32_t n = 0;
    for (char c : port) {
        if (c < '0' || c > '9') return false;
        n = n * 10 + (uint32_t)(c - '0');
    }
    if (n == 0 || n > 65535) return false;
    a.port = (uint16_t)n;
    out = a;
    return true;
}

bool parse_addr(std::string_view text, Addr& out) {
    if (!text.empty() && text[0] == '[') return parse_addr6(text, out);
    uint32_t parts[5];
    size_t n = 0;
    uint32_t cur = 0;
    size_t digits = 0;
    for (size_t i = 0; i <= text.size(); i++) {
        char c = i < text.size() ? text[i] : '\0';
        if (c >= '0' && c <= '9') {
            if (++digits > 5) return false;
            cur = cur * 10 + (uint32_t)(c - '0');
            continue;
        }
        bool sep = n < 3 ? c == '.' : n == 3 ? c == ':' : c == '\0';
        if (!sep || digits == 0) return false;
        parts[n++] = cur;
        cur = 0;
        digits = 0;
        if (n == 5) break;
    }
    if (n != 5) return false;
    for (int i = 0; i < 4; i++)
        if (parts[i] > 255) return false;
    if (parts[4] == 0 || parts[4] > 65535) return false;
    out = Addr{parts[0] << 24 | parts[1] << 16 | parts[2] << 8 | parts[3], (uint16_t)parts[4]};
    return true;
}

bool resolve(const char* host, uint16_t port, Addr& out) {
    if (!net_ready()) return false;
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(host, nullptr, &hints, &res) != 0 || !res) return false;
    out = from_sockaddr(*reinterpret_cast<const sockaddr_in*>(res->ai_addr));
    out.port = port;
    freeaddrinfo(res);
    return true;
}

UdpSocket::~UdpSocket() { close(); }

UdpSocket::UdpSocket(UdpSocket&& o) noexcept
    : fd_(o.fd_), fd6_(o.fd6_), seal_(std::move(o.seal_)), deaf6_(o.deaf6_) {
    o.fd_ = o.fd6_ = kNoSocket;
}

UdpSocket& UdpSocket::operator=(UdpSocket&& o) noexcept {
    if (this != &o) {
        close();
        fd_ = o.fd_;
        fd6_ = o.fd6_;
        seal_ = std::move(o.seal_);
        deaf6_ = o.deaf6_;
        o.fd_ = o.fd6_ = kNoSocket;
    }
    return *this;
}

void UdpSocket::seal(const SealKey& key, bool (*in_clear)(const uint8_t* p, size_t n)) {
    seal_ = key == no_seal ? nullptr : std::make_shared<PacketSeal>(key, in_clear);
}

SealKey UdpSocket::seal_key() const { return seal_ ? seal_->key() : no_seal; }

bool UdpSocket::send_to(Addr to, const void* data, size_t size) {
    const uint8_t* p = static_cast<const uint8_t*>(data);
    if (!seal_ || seal_->in_clear(p, size)) return put(to, data, size);
    uint8_t out[PacketSeal::MAX_SEALED];
    const size_t n = seal_->seal(p, size, out);
    return n && put(to, out, n);
}

int UdpSocket::recv_from(void* buf, size_t cap, Addr& from, int timeout_ms) {
    if (!seal_) return get(buf, cap, from, timeout_ms);
    uint8_t in[PacketSeal::MAX_SEALED], plain[PacketSeal::MAX_SEALED];
    const int64_t until = now_ms() + timeout_ms;
    // What fails the check doesn't end the wait; only so many a call, so that a flood can't hold the caller here.
    for (int k = 0; k < 64; k++) {
        Addr at;
        const int n = get(in, sizeof in, at, k == 0 ? timeout_ms : int(std::max<int64_t>(0, until - now_ms())));
        if (n <= 0) return n;
        const bool clear = seal_->in_clear(in, size_t(n));
        const size_t size = clear ? size_t(n) : seal_->open(in, size_t(n), plain);
        if (!size) continue;
        from = at;
        const size_t fits = std::min(size, cap);
        memcpy(buf, clear ? in : plain, fits);
        return int(fits);
    }
    return 0;
}

#ifndef __EMSCRIPTEN__  // a page's room socket is WebRTC data channels (webrtc.cpp)

// Without this, an ICMP "port unreachable" for one probe fails every later recvfrom on Windows with WSAECONNRESET.
static void ignore_unreachable([[maybe_unused]] sock_t s) {
#ifdef _WIN32
    BOOL off = FALSE;
    DWORD ret = 0;
    WSAIoctl(s, _WSAIOW(IOC_VENDOR, 12) /* SIO_UDP_CONNRESET */, &off, sizeof off, nullptr, 0, &ret, nullptr, nullptr);
#endif
}

bool UdpSocket::open(uint16_t port) {
    close();
    if (!net_ready()) return false;
    sock_t s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if ((intptr_t)s == kNoSocket) return false;
    fd_ = (intptr_t)s;
    ignore_unreachable(s);
    sockaddr_in sa = to_sockaddr(Addr{0, port});
    if (bind(s, reinterpret_cast<sockaddr*>(&sa), sizeof sa) != 0) {
        close();
        return false;
    }
    return true;
}

bool UdpSocket::open6(Addr at) {
    if (fd6_ != kNoSocket) close_native(fd6_);
    fd6_ = kNoSocket;
    deaf6_ = false;
    if (!at.is6() || !net_ready()) return false;
    const bool any_port = at.port == 0;
    if (any_port) at.port = local_addr().port;
    for (int i = 0; i < (any_port ? 2 : 1); i++, at.port = 0) {
        sock_t s = socket(AF_INET6, SOCK_DGRAM, IPPROTO_UDP);
        if ((intptr_t)s == kNoSocket) return false;
        int on = 1;
        setsockopt(s, IPPROTO_IPV6, IPV6_V6ONLY, reinterpret_cast<const char*>(&on), sizeof on);
        ignore_unreachable(s);
        sockaddr_in6 sa = to_sockaddr6(at);
        if (bind(s, reinterpret_cast<sockaddr*>(&sa), sizeof sa) == 0) {
            fd6_ = (intptr_t)s;
            return true;
        }
        close_native((intptr_t)s);
    }
    return false;
}

Addr UdpSocket::local_addr6() const {
    sockaddr_in6 sa{};
    socklen_t len = sizeof sa;
    if (fd6_ == kNoSocket || getsockname((sock_t)fd6_, reinterpret_cast<sockaddr*>(&sa), &len) != 0) return {};
    return from_sockaddr(sa);
}

bool UdpSocket::is_open() const { return fd_ != kNoSocket; }

void UdpSocket::close() {
    if (fd_ != kNoSocket) close_native(fd_);
    if (fd6_ != kNoSocket) close_native(fd6_);
    fd_ = fd6_ = kNoSocket;
    seal_.reset();
    deaf6_ = false;
}

bool UdpSocket::put(Addr to, const void* data, size_t size) {
    if (to.is6()) {
        if (fd6_ == kNoSocket) return false;
        sockaddr_in6 sa6 = to_sockaddr6(to);
        return sendto((sock_t)fd6_, static_cast<const char*>(data), (int)size, 0, reinterpret_cast<sockaddr*>(&sa6),
                      sizeof sa6) == (int)size;
    }
    sockaddr_in sa = to_sockaddr(to);
    return sendto((sock_t)fd_, static_cast<const char*>(data), (int)size, 0, reinterpret_cast<sockaddr*>(&sa),
                  sizeof sa) == (int)size;
}

int UdpSocket::get(void* buf, size_t cap, Addr& from, int timeout_ms) {
    if (fd_ == kNoSocket) return -1;
    const bool both = fd6_ != kNoSocket && !deaf6_;
#ifdef _WIN32
    WSAPOLLFD p[2]{};
    p[0].fd = (SOCKET)fd_;
    p[1].fd = (SOCKET)fd6_;
    p[0].events = p[1].events = POLLRDNORM;
    int r = WSAPoll(p, both ? 2 : 1, timeout_ms);
#else
    pollfd p[2]{};
    p[0].fd = (int)fd_;
    p[1].fd = (int)fd6_;
    p[0].events = p[1].events = POLLIN;
    int r = poll(p, both ? 2 : 1, timeout_ms);
    if (r < 0 && errno == EINTR) return 0;
#endif
    if (r < 0) return -1;
    if (r == 0) return 0;
    const bool six = both && p[1].revents && (six_first_ || !p[0].revents);
    six_first_ = !six;
    sockaddr_in sa{};
    sockaddr_in6 sa6{};
    socklen_t len = six ? sizeof sa6 : sizeof sa;
    int n = (int)recvfrom((sock_t)(six ? fd6_ : fd_), static_cast<char*>(buf), (int)cap, 0,
                          six ? reinterpret_cast<sockaddr*>(&sa6) : reinterpret_cast<sockaddr*>(&sa), &len);
    if (n < 0) {
#ifdef _WIN32
        int e = WSAGetLastError();
        if (e == WSAEMSGSIZE) { // cut to cap, as POSIX does; the sender is filled in all the same
            from = six ? from_sockaddr(sa6) : from_sockaddr(sa);
            return (int)cap;
        }
        if (e == WSAECONNRESET || e == WSAEWOULDBLOCK) return 0;
#else
        if (errno == ECONNREFUSED || errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) return 0;
#endif
        if (!six) return -1;
        deaf6_ = true;  // IPv4 goes on without it
        return 0;
    }
    from = six ? from_sockaddr(sa6) : from_sockaddr(sa);
    return n;
}

bool UdpSocket::connect(Addr to) {
    sockaddr_in sa = to_sockaddr(to);
    return ::connect((sock_t)fd_, reinterpret_cast<sockaddr*>(&sa), sizeof sa) == 0;
}

bool UdpSocket::send(const void* data, size_t size) {
    return ::send((sock_t)fd_, static_cast<const char*>(data), (int)size, 0) == (int)size;
}

Addr UdpSocket::local_addr() const {
    sockaddr_in sa{};
    socklen_t len = sizeof sa;
    if (getsockname((sock_t)fd_, reinterpret_cast<sockaddr*>(&sa), &len) != 0) return {};
    return from_sockaddr(sa);
}

intptr_t UdpSocket::release() {
    if (fd6_ != kNoSocket) close_native(fd6_);
    fd6_ = kNoSocket;
    intptr_t fd = fd_;
    fd_ = kNoSocket;
    return fd;
}

#endif  // __EMSCRIPTEN__

// ---- TCP ----

namespace {

// Waits up to timeout_ms for the socket to read (or, with `write`, to finish connecting). 1 ready, 0 not, -1 error.
int wait_ready(intptr_t fd, bool write, int timeout_ms) {
#ifdef _WIN32
    WSAPOLLFD p{};
    p.fd = (SOCKET)fd;
    p.events = write ? POLLWRNORM : POLLRDNORM;
    int r = WSAPoll(&p, 1, timeout_ms);
#else
    pollfd p{};
    p.fd = (int)fd;
    p.events = write ? POLLOUT : POLLIN;
    int r = poll(&p, 1, timeout_ms);
#endif
    if (r < 0) return -1;
    if (r == 0) return 0;
    if (write && (p.revents & (POLLERR | POLLHUP))) return -1;
    return 1;
}

void set_blocking(intptr_t fd, bool blocking) {
#ifdef _WIN32
    u_long nb = blocking ? 0 : 1;
    ioctlsocket((SOCKET)fd, FIONBIO, &nb);
#else
    int f = fcntl((int)fd, F_GETFL, 0);
    fcntl((int)fd, F_SETFL, blocking ? f & ~O_NONBLOCK : f | O_NONBLOCK);
#endif
}

} // namespace

TcpStream::~TcpStream() { close(); }

TcpStream::TcpStream(TcpStream&& o) noexcept : fd_(o.fd_) { o.fd_ = kNoSocket; }

TcpStream& TcpStream::operator=(TcpStream&& o) noexcept {
    if (this != &o) {
        close();
        fd_ = o.fd_;
        o.fd_ = kNoSocket;
    }
    return *this;
}

bool TcpStream::connect(Addr to, int timeout_ms) {
    close();
    if (!net_ready()) return false;
    sock_t s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if ((intptr_t)s == kNoSocket) return false;
    fd_ = (intptr_t)s;
    set_blocking(fd_, false);
    sockaddr_in sa = to_sockaddr(to);
    if (::connect(s, reinterpret_cast<sockaddr*>(&sa), sizeof sa) != 0) {
#ifdef _WIN32
        bool pending = WSAGetLastError() == WSAEWOULDBLOCK;
#else
        bool pending = errno == EINPROGRESS;
#endif
        int err = 0;
        socklen_t len = sizeof err;
        if (!pending || wait_ready(fd_, true, timeout_ms) != 1 ||
            getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&err), &len) != 0 || err != 0) {
            close();
            return false;
        }
    }
    set_blocking(fd_, true);
    return true;
}

bool TcpStream::send_all(const void* data, size_t size) {
    const char* p = static_cast<const char*>(data);
    while (size) {
#ifdef _WIN32
        int n = (int)::send((sock_t)fd_, p, (int)size, 0);
#else
        int n = (int)::send((sock_t)fd_, p, size, MSG_NOSIGNAL);  // a closed peer is an error, not SIGPIPE
#endif
        if (n <= 0) return false;
        p += n;
        size -= (size_t)n;
    }
    return true;
}

int TcpStream::recv(void* buf, size_t cap, int timeout_ms) {
    if (fd_ == kNoSocket || wait_ready(fd_, false, timeout_ms) != 1) return -1;
    int n = (int)::recv((sock_t)fd_, static_cast<char*>(buf), (int)cap, 0);
    return n < 0 ? -1 : n;
}

void TcpStream::close() {
    if (fd_ != kNoSocket) close_native(fd_);
    fd_ = kNoSocket;
}

TcpListener::~TcpListener() { close(); }

bool TcpListener::open(uint16_t port) {
    close();
    if (!net_ready()) return false;
    sock_t s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if ((intptr_t)s == kNoSocket) return false;
    fd_ = (intptr_t)s;
    sockaddr_in sa = to_sockaddr(Addr{0x7F000001u, port});
    if (bind(s, reinterpret_cast<sockaddr*>(&sa), sizeof sa) != 0 || listen(s, 8) != 0) {
        close();
        return false;
    }
    return true;
}

uint16_t TcpListener::port() const {
    sockaddr_in sa{};
    socklen_t len = sizeof sa;
    if (getsockname((sock_t)fd_, reinterpret_cast<sockaddr*>(&sa), &len) != 0) return 0;
    return ntohs(sa.sin_port);
}

bool TcpListener::accept(TcpStream& out, int timeout_ms) {
    if (fd_ == kNoSocket || wait_ready(fd_, false, timeout_ms) != 1) return false;
    sock_t s = ::accept((sock_t)fd_, nullptr, nullptr);
    if ((intptr_t)s == kNoSocket) return false;
    out.close();
    out.fd_ = (intptr_t)s;
    return true;
}

void TcpListener::close() {
    if (fd_ != kNoSocket) close_native(fd_);
    fd_ = kNoSocket;
}

uint32_t local_ip_toward(Addr toward) {
    UdpSocket s;
    if (!s.open(0) || !s.connect(toward)) return 0;
    return s.local_addr().ip;
}

Addr local_ip6() {
#ifdef __EMSCRIPTEN__
    return {};
#else
    Addr out, there;
    parse_addr("[2001:4860:4860::8888]:53", there);  // any address on the internet: connect() on UDP sends nothing
    if (!net_ready()) return out;
    sock_t s = socket(AF_INET6, SOCK_DGRAM, IPPROTO_UDP);
    if ((intptr_t)s == kNoSocket) return out;
    sockaddr_in6 sa = to_sockaddr6(there);
    socklen_t len = sizeof sa;
    if (::connect(s, reinterpret_cast<sockaddr*>(&sa), sizeof sa) == 0 &&
        getsockname(s, reinterpret_cast<sockaddr*>(&sa), &len) == 0)
        out = from_sockaddr(sa);
    out.port = 0;
    close_native((intptr_t)s);
    return out;
#endif
}

int64_t now_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

int64_t now_us() {
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}

} // namespace netplay
