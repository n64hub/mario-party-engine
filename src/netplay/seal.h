// AES-256-GCM, and the seal on a room's packets: what the mailbox's notes (mailbox.h) and a room code's packets
// (udp.h, UdpSocket::seal) are encrypted with. Written here from NIST SP 800-38D and FIPS 197, so no crypto library is
// needed.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace netplay {

// A key made ready once, for many packets. open() is false when the tag does not match (another key, or damaged), and
// writes nothing then. No two seals under one key may share a nonce. Any number of threads may use one at a time.
class Aes256Gcm {
public:
    explicit Aes256Gcm(const uint8_t key[32]);
    void seal(const uint8_t nonce[12], const uint8_t* in, size_t n, uint8_t* out, uint8_t tag[16]) const;
    bool open(const uint8_t nonce[12], const uint8_t* in, size_t n, const uint8_t tag[16], uint8_t* out) const;

private:
    void encrypt(const uint8_t in[16], uint8_t out[16]) const;
    void counter(const uint8_t nonce[12], const uint8_t* in, size_t n, uint8_t* out) const;
    void tag_of(const uint8_t nonce[12], const uint8_t* c, size_t n, uint8_t tag[16]) const;
    uint8_t rk_[240];              // AES's round keys
    uint64_t hi_[16], lo_[16];     // GCM's hash key times each 4-bit number
};

// The same for one note: a 12-byte nonce and a 16-byte tag, no associated data.
void aes256gcm_seal(const uint8_t key[32], const uint8_t nonce[12], const uint8_t* in, size_t n, uint8_t* out,
                    uint8_t tag[16]);
bool aes256gcm_open(const uint8_t key[32], const uint8_t nonce[12], const uint8_t* in, size_t n, const uint8_t tag[16],
                    uint8_t* out);

using SealKey = std::array<uint8_t, 32>;
constexpr SealKey no_seal{};                                // all zeros: none
std::string seal_key_text(const SealKey& key);              // 64 lower-case hex digits
bool parse_seal_key(std::string_view text, SealKey& key);   // those alone, and never no_seal's

// One socket's packets under a room's key, which everyone in the room has: a sealed one is "MPSL", the sender's random
// id (6 bytes) and its count of packets (6), which are the nonce, then the ciphertext and the tag. Each socket has an
// id of its own, so no nonce is used twice, a match's new copy of the program included.
//
// A packet is taken once: a sender's counts are remembered WINDOW back, and what is older, or its own, is refused.
// Whoever isn't in the room can then neither read a packet, nor make or change one, nor send one again to a socket that
// has had it. seal() may be called on any thread, open() on one at a time.
class PacketSeal {
public:
    static constexpr size_t OVERHEAD = 32;
    static constexpr size_t MAX_SEALED = 2048;
    static constexpr uint64_t WINDOW = 1024;

    PacketSeal(const SealKey& key, bool (*in_clear)(const uint8_t* p, size_t n));
    const SealKey& key() const { return key_; }
    // Whether this packet goes, and comes, as it is.
    bool in_clear(const uint8_t* p, size_t n) const { return in_clear_ && in_clear_(p, n); }
    // Their result's size, into out (MAX_SEALED bytes); 0: too big to seal, or not to be taken.
    size_t seal(const uint8_t* p, size_t n, uint8_t* out);
    size_t open(const uint8_t* p, size_t n, uint8_t* out);

private:
    struct Sender {
        uint64_t id = 0;
        uint64_t last = 0;                     // the highest count taken
        uint64_t used = 0;                     // when, by opened_
        std::array<uint64_t, WINDOW / 64> had{};  // a bit for each count in (last - WINDOW, last], at count % WINDOW
    };
    bool fresh(uint64_t id, uint64_t count) const;
    void take(uint64_t id, uint64_t count);

    SealKey key_;
    Aes256Gcm gcm_;
    bool (*in_clear_)(const uint8_t*, size_t);
    uint64_t id_ = 0;
    std::atomic<uint64_t> count_{0};
    uint64_t opened_ = 0;
    std::array<Sender, 32> senders_;  // the players' sockets, and the ones they had before; the longest silent goes
};

}  // namespace netplay
