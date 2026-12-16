// stun.h says what this is.

#include "stun.h"

#include <cstring>
#include <random>

namespace netplay {

namespace {

constexpr uint16_t kBindingRequest = 0x0001;
constexpr uint16_t kBindingSuccess = 0x0101;
constexpr uint16_t kAttrMappedAddress = 0x0001;
constexpr uint16_t kAttrXorMappedAddress = 0x0020;

uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] << 8 | p[1]); }
uint32_t rd32(const uint8_t* p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

} // namespace

void random_bytes(uint8_t* out, size_t n) {
    static thread_local std::random_device rd;
    for (size_t i = 0; i < n; i += 4) {
        uint32_t v = rd();
        for (size_t j = 0; j < 4 && i + j < n; j++) out[i + j] = (uint8_t)(v >> (8 * j));
    }
}

void stun_binding_request(uint8_t out[kStunHeaderSize], const uint8_t txn[12]) {
    out[0] = kBindingRequest >> 8;
    out[1] = kBindingRequest & 0xff;
    out[2] = out[3] = 0; // no attributes
    out[4] = kStunMagicCookie >> 24;
    out[5] = (kStunMagicCookie >> 16) & 0xff;
    out[6] = (kStunMagicCookie >> 8) & 0xff;
    out[7] = kStunMagicCookie & 0xff;
    memcpy(out + 8, txn, 12);
}

bool stun_looks_like(const uint8_t* p, size_t n) {
    if (n < kStunHeaderSize || (p[0] & 0xc0) != 0 || rd32(p + 4) != kStunMagicCookie) return false;
    size_t len = rd16(p + 2);
    return (len & 3) == 0 && kStunHeaderSize + len <= n;
}

bool stun_parse_binding_response(const uint8_t* p, size_t n, const uint8_t txn[12], Addr& mapped) {
    if (!stun_looks_like(p, n) || rd16(p) != kBindingSuccess || memcmp(p + 8, txn, 12) != 0) return false;
    const uint8_t* a = p + kStunHeaderSize;
    const uint8_t* end = a + rd16(p + 2);
    bool have_plain = false;
    Addr plain;
    while (end - a >= 4) {
        uint16_t type = rd16(a);
        size_t len = rd16(a + 2);
        const uint8_t* v = a + 4;
        if ((size_t)(end - v) < len) return false;
        // Family 0x01 is IPv4: 1 reserved byte, the family, the port, 4 bytes of address.
        if ((type == kAttrXorMappedAddress || type == kAttrMappedAddress) && len >= 8 && v[1] == 0x01) {
            Addr got{rd32(v + 4), rd16(v + 2)};
            if (type == kAttrXorMappedAddress) {
                got.port ^= (uint16_t)(kStunMagicCookie >> 16);
                got.ip ^= kStunMagicCookie;
                mapped = got;
                return true;
            }
            plain = got;
            have_plain = true;
        }
        a = v + ((len + 3) & ~(size_t)3);
    }
    if (have_plain) mapped = plain;
    return have_plain;
}

bool stun_query(UdpSocket& sock, Addr server, Addr& mapped, int timeout_ms) {
    uint8_t txn[12], req[kStunHeaderSize], buf[576];
    random_bytes(txn, sizeof txn);
    stun_binding_request(req, txn);
    const int64_t give_up = now_ms() + timeout_ms;
    int64_t next_send = 0;
    int rto = 250;
    for (;;) {
        int64_t now = now_ms();
        if (now >= give_up) return false;
        if (now >= next_send) {
            sock.send_to(server, req, sizeof req);
            next_send = now + rto;
            rto *= 2;
        }
        int64_t until = next_send < give_up ? next_send : give_up;
        Addr from;
        int n = sock.recv_from(buf, sizeof buf, from, (int)(until - now));
        if (n < 0) return false;
        if (n > 0 && from == server && stun_parse_binding_response(buf, (size_t)n, txn, mapped)) return true;
    }
}

} // namespace netplay
