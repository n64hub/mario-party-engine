// seal.h says what this is.
#include "seal.h"

#include "stun.h"  // random_bytes

#include <cstring>

namespace netplay {

// ---- AES-256 (FIPS 197) and GCM (NIST SP 800-38D) ----

namespace {

struct Sbox {
    uint8_t t[256];
    Sbox() {  // the multiplicative inverse in GF(2^8), then the affine map (FIPS 197 §5.1.1), walking the field by 3
        auto rotl = [](uint8_t x, int s) { return uint8_t(x << s | x >> (8 - s)); };
        uint8_t p = 1, q = 1;
        do {
            p = uint8_t(p ^ (p << 1) ^ (p & 0x80 ? 0x1B : 0));  // p * 3
            q ^= uint8_t(q << 1);                                // q / 3
            q ^= uint8_t(q << 2);
            q ^= uint8_t(q << 4);
            if (q & 0x80) q ^= 0x09;
            t[p] = uint8_t(q ^ rotl(q, 1) ^ rotl(q, 2) ^ rotl(q, 3) ^ rotl(q, 4) ^ 0x63);
        } while (p != 1);
        t[0] = 0x63;
    }
};
const Sbox& sbox() {
    static const Sbox s;
    return s;
}

uint8_t xtime(uint8_t x) { return uint8_t(x << 1 ^ (x & 0x80 ? 0x1B : 0)); }

struct Block128 {
    uint64_t hi = 0, lo = 0;
};
uint64_t load(const uint8_t* p, int n) {
    uint64_t v = 0;
    for (int i = 0; i < n; i++) v = v << 8 | p[i];
    return v;
}
void store(uint64_t v, uint8_t* p, int n) {
    for (int i = n - 1; i >= 0; i--, v >>= 8) p[i] = uint8_t(v);
}
Block128 times_x(Block128 v) {  // SP 800-38D §6.3's step: a shift right, as GCM's bits run the other way
    const bool lsb = v.lo & 1;
    v.lo = v.lo >> 1 | v.hi << 63;
    v.hi >>= 1;
    if (lsb) v.hi ^= 0xE100000000000000ull;
    return v;
}

// What the four bits a shift by 4 drops come back as, in the top 16 bits.
struct Dropped {
    uint64_t t[16];
    Dropped() {
        for (uint64_t r = 0; r < 16; r++) {
            Block128 b{0, r};
            for (int i = 0; i < 4; i++) b = times_x(b);
            t[r] = b.hi;
        }
    }
};
const Dropped& dropped() {
    static const Dropped d;
    return d;
}

}  // namespace

Aes256Gcm::Aes256Gcm(const uint8_t key[32]) {
    const uint8_t* S = sbox().t;
    memcpy(rk_, key, 32);
    uint8_t rcon = 1;
    for (int i = 8; i < 60; i++) {
        uint8_t t[4];
        memcpy(t, rk_ + 4 * (i - 1), 4);
        if (i % 8 == 0) {
            uint8_t f = t[0];
            t[0] = uint8_t(S[t[1]] ^ rcon);
            t[1] = S[t[2]];
            t[2] = S[t[3]];
            t[3] = S[f];
            rcon = xtime(rcon);
        } else if (i % 8 == 4) {
            for (uint8_t& b : t) b = S[b];
        }
        for (int k = 0; k < 4; k++) rk_[4 * i + k] = uint8_t(rk_[4 * (i - 8) + k] ^ t[k]);
    }
    // H times each 4-bit number, whose top bit is x^0
    uint8_t zero[16] = {}, h[16];
    encrypt(zero, h);
    Block128 v{load(h, 8), load(h + 8, 8)};
    hi_[0] = lo_[0] = 0;
    for (int bit = 8; bit; bit >>= 1, v = times_x(v)) {
        hi_[bit] = v.hi;
        lo_[bit] = v.lo;
    }
    for (int i = 1; i < 16; i++) {
        const int low = i & -i;
        if (i == low) continue;
        hi_[i] = hi_[low] ^ hi_[i ^ low];
        lo_[i] = lo_[low] ^ lo_[i ^ low];
    }
}

void Aes256Gcm::encrypt(const uint8_t in[16], uint8_t out[16]) const {
    const uint8_t* S = sbox().t;
    uint8_t s[16], u[16];
    for (int i = 0; i < 16; i++) s[i] = uint8_t(in[i] ^ rk_[i]);
    for (int round = 1; round <= 14; round++) {
        for (int c = 0; c < 4; c++)  // SubBytes and ShiftRows: row r moves left by r
            for (int r = 0; r < 4; r++) u[r + 4 * c] = S[s[r + 4 * ((c + r) % 4)]];
        if (round < 14) {
            for (int c = 0; c < 4; c++) {  // MixColumns
                uint8_t* a = u + 4 * c;
                uint8_t a0 = a[0], a1 = a[1], a2 = a[2], a3 = a[3], all = uint8_t(a0 ^ a1 ^ a2 ^ a3);
                a[0] = uint8_t(a0 ^ all ^ xtime(uint8_t(a0 ^ a1)));
                a[1] = uint8_t(a1 ^ all ^ xtime(uint8_t(a1 ^ a2)));
                a[2] = uint8_t(a2 ^ all ^ xtime(uint8_t(a2 ^ a3)));
                a[3] = uint8_t(a3 ^ all ^ xtime(uint8_t(a3 ^ a0)));
            }
        }
        for (int i = 0; i < 16; i++) s[i] = uint8_t(u[i] ^ rk_[16 * round + i]);
    }
    memcpy(out, s, 16);
}

// Counter mode from the nonce's second block on (the first is the tag's).
void Aes256Gcm::counter(const uint8_t nonce[12], const uint8_t* in, size_t n, uint8_t* out) const {
    uint8_t ctr[16], ks[16];
    memcpy(ctr, nonce, 12);
    uint32_t block = 2;
    for (size_t at = 0; at < n; at += 16, block++) {
        store(block, ctr + 12, 4);
        encrypt(ctr, ks);
        for (size_t i = 0; i < 16 && at + i < n; i++) out[at + i] = uint8_t(in[at + i] ^ ks[i]);
    }
}

// The tag of ciphertext c (n bytes), no associated data.
void Aes256Gcm::tag_of(const uint8_t nonce[12], const uint8_t* c, size_t n, uint8_t tag[16]) const {
    const uint64_t* back = dropped().t;
    Block128 y;
    auto times_h = [&] {
        Block128 z;
        for (int i = 0; i < 32; i++) {  // y's 4-bit numbers from its last on
            const int four = int((i < 16 ? y.lo >> (4 * i) : y.hi >> (4 * (i - 16))) & 15);
            if (i) {
                const uint64_t gone = back[z.lo & 15];
                z.lo = z.lo >> 4 | z.hi << 60;
                z.hi = z.hi >> 4 ^ gone;
            }
            z.hi ^= hi_[four];
            z.lo ^= lo_[four];
        }
        y = z;
    };
    for (size_t at = 0; at < n; at += 16) {
        uint8_t block[16] = {};
        memcpy(block, c + at, n - at < 16 ? n - at : 16);
        y.hi ^= load(block, 8);
        y.lo ^= load(block + 8, 8);
        times_h();
    }
    y.lo ^= uint64_t(n) * 8;  // len(A) = 0 in the high half, len(C) in bits in the low
    times_h();
    uint8_t first[16], pad[16];
    memcpy(first, nonce, 12);
    store(1, first + 12, 4);
    encrypt(first, pad);
    store(y.hi, tag, 8);
    store(y.lo, tag + 8, 8);
    for (int i = 0; i < 16; i++) tag[i] ^= pad[i];
}

void Aes256Gcm::seal(const uint8_t nonce[12], const uint8_t* in, size_t n, uint8_t* out, uint8_t tag[16]) const {
    counter(nonce, in, n, out);
    tag_of(nonce, out, n, tag);
}

bool Aes256Gcm::open(const uint8_t nonce[12], const uint8_t* in, size_t n, const uint8_t tag[16], uint8_t* out) const {
    uint8_t want[16], diff = 0;
    tag_of(nonce, in, n, want);
    for (int i = 0; i < 16; i++) diff |= uint8_t(want[i] ^ tag[i]);
    if (diff) return false;
    counter(nonce, in, n, out);
    return true;
}

void aes256gcm_seal(const uint8_t key[32], const uint8_t nonce[12], const uint8_t* in, size_t n, uint8_t* out,
                    uint8_t tag[16]) {
    Aes256Gcm(key).seal(nonce, in, n, out, tag);
}

bool aes256gcm_open(const uint8_t key[32], const uint8_t nonce[12], const uint8_t* in, size_t n, const uint8_t tag[16],
                    uint8_t* out) {
    return Aes256Gcm(key).open(nonce, in, n, tag, out);
}

// ---- a room's key and its packets ----

std::string seal_key_text(const SealKey& key) {
    std::string s;
    for (uint8_t b : key) {
        s += "0123456789abcdef"[b >> 4];
        s += "0123456789abcdef"[b & 15];
    }
    return s;
}

bool parse_seal_key(std::string_view text, SealKey& key) {
    if (text.size() != 64) return false;
    SealKey k{};
    for (size_t i = 0; i < 64; i++) {
        const char ch = text[i];
        const int d = ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : -1;
        if (d < 0) return false;
        k[i / 2] = uint8_t(k[i / 2] << 4 | d);
    }
    if (k == no_seal) return false;
    key = k;
    return true;
}

namespace {
constexpr uint8_t SEALED[4] = {'M', 'P', 'S', 'L'};
constexpr size_t HEAD = 16;  // SEALED and the nonce
}  // namespace

PacketSeal::PacketSeal(const SealKey& key, bool (*in_clear)(const uint8_t* p, size_t n))
    : key_(key), gcm_(key.data()), in_clear_(in_clear) {
    uint8_t r[6] = {};
    while (!id_) {  // 0 is a free place in senders_
        random_bytes(r, sizeof r);
        id_ = load(r, 6);
    }
}

size_t PacketSeal::seal(const uint8_t* p, size_t n, uint8_t* out) {
    if (!n || n + OVERHEAD > MAX_SEALED) return 0;
    memcpy(out, SEALED, 4);
    store(id_, out + 4, 6);
    store(++count_, out + 10, 6);
    gcm_.seal(out + 4, p, n, out + HEAD, out + HEAD + n);
    return n + OVERHEAD;
}

size_t PacketSeal::open(const uint8_t* p, size_t n, uint8_t* out) {
    if (n <= OVERHEAD || n > MAX_SEALED || memcmp(p, SEALED, 4) != 0) return 0;
    const uint64_t id = load(p + 4, 6), count = load(p + 10, 6);
    const size_t size = n - OVERHEAD;
    if (!fresh(id, count) || !gcm_.open(p + 4, p + HEAD, size, p + HEAD + size, out)) return 0;
    take(id, count);
    return size;
}

bool PacketSeal::fresh(uint64_t id, uint64_t count) const {
    if (!id || id == id_ || !count) return false;
    for (const Sender& s : senders_) {
        if (s.id != id) continue;
        if (count > s.last) return true;
        if (s.last - count >= WINDOW) return false;
        return !(s.had[count % WINDOW / 64] >> (count % 64) & 1);
    }
    return true;
}

void PacketSeal::take(uint64_t id, uint64_t count) {  // after its tag has matched: a stranger's packet takes no place
    Sender* s = &senders_[0];
    for (Sender& x : senders_) {
        if (x.id == id) {
            s = &x;
            break;
        }
        if (x.used < s->used) s = &x;
    }
    if (s->id != id) {
        *s = Sender{};
        s->id = id;
    }
    s->used = ++opened_;
    if (count > s->last) {
        if (count - s->last >= WINDOW) {
            s->had.fill(0);
        } else {
            for (uint64_t c = s->last + 1; c < count; c++) s->had[c % WINDOW / 64] &= ~(1ull << (c % 64));
        }
        s->last = count;
    }
    s->had[count % WINDOW / 64] |= 1ull << (count % 64);
}

}  // namespace netplay
