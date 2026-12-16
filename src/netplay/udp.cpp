// udp.h says what this is.

#include "udp.h"

#include <chrono>
#include <cstdio>
#include <cstring>

#ifdef _WIN32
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

} // namespace

std::string to_string(Addr a) {
    char buf[32];
    snprintf(buf, sizeof buf, "%u.%u.%u.%u:%u", (a.ip >> 24) & 255, (a.ip >> 16) & 255, (a.ip >> 8) & 255, a.ip & 255,
             a.port);
    return buf;
}

bool parse_addr(std::string_view text, Addr& out) {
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
    out.ip = parts[0] << 24 | parts[1] << 16 | parts[2] << 8 | parts[3];
    out.port = (uint16_t)parts[4];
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

UdpSocket::UdpSocket(UdpSocket&& o) noexcept : fd_(o.fd_) { o.fd_ = kNoSocket; }

UdpSocket& UdpSocket::operator=(UdpSocket&& o) noexcept {
    if (this != &o) {
        close();
        fd_ = o.fd_;
        o.fd_ = kNoSocket;
    }
    return *this;
}

bool UdpSocket::open(uint16_t port) {
    close();
    if (!net_ready()) return false;
    sock_t s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if ((intptr_t)s == kNoSocket) return false;
    fd_ = (intptr_t)s;
#ifdef _WIN32
    // Without this, an ICMP "port unreachable" for one probe fails every later recvfrom with WSAECONNRESET.
    BOOL off = FALSE;
    DWORD ret = 0;
    WSAIoctl(s, _WSAIOW(IOC_VENDOR, 12) /* SIO_UDP_CONNRESET */, &off, sizeof off, nullptr, 0, &ret, nullptr, nullptr);
#endif
    sockaddr_in sa = to_sockaddr(Addr{0, port});
    if (bind(s, reinterpret_cast<sockaddr*>(&sa), sizeof sa) != 0) {
        close();
        return false;
    }
    return true;
}

bool UdpSocket::is_open() const { return fd_ != kNoSocket; }

void UdpSocket::close() {
    if (fd_ != kNoSocket) close_native(fd_);
    fd_ = kNoSocket;
}

bool UdpSocket::send_to(Addr to, const void* data, size_t size) {
    sockaddr_in sa = to_sockaddr(to);
    return sendto((sock_t)fd_, static_cast<const char*>(data), (int)size, 0, reinterpret_cast<sockaddr*>(&sa),
                  sizeof sa) == (int)size;
}

int UdpSocket::recv_from(void* buf, size_t cap, Addr& from, int timeout_ms) {
    if (fd_ == kNoSocket) return -1;
#ifdef _WIN32
    WSAPOLLFD p{};
    p.fd = (SOCKET)fd_;
    p.events = POLLRDNORM;
    int r = WSAPoll(&p, 1, timeout_ms);
#else
    pollfd p{};
    p.fd = (int)fd_;
    p.events = POLLIN;
    int r = poll(&p, 1, timeout_ms);
    if (r < 0 && errno == EINTR) return 0;
#endif
    if (r < 0) return -1;
    if (r == 0) return 0;
    sockaddr_in sa{};
    socklen_t len = sizeof sa;
    int n = (int)recvfrom((sock_t)fd_, static_cast<char*>(buf), (int)cap, 0, reinterpret_cast<sockaddr*>(&sa), &len);
    if (n < 0) {
#ifdef _WIN32
        int e = WSAGetLastError();
        if (e == WSAEMSGSIZE) { // cut to cap, as POSIX does; the sender is filled in all the same
            from = from_sockaddr(sa);
            return (int)cap;
        }
        if (e == WSAECONNRESET || e == WSAEWOULDBLOCK) return 0;
#else
        if (errno == ECONNREFUSED || errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) return 0;
#endif
        return -1;
    }
    from = from_sockaddr(sa);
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
    intptr_t fd = fd_;
    fd_ = kNoSocket;
    return fd;
}

uint32_t local_ip_toward(Addr toward) {
    UdpSocket s;
    if (!s.open(0) || !s.connect(toward)) return 0;
    return s.local_addr().ip;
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
