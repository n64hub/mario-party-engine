// Room codes (room_code.h) and the mailbox's sealing and reading (mailbox.h), with no network. Checks:
//   gcm      AES-256-GCM against NIST's test vectors (the GCM spec's test cases 13-15), a round trip of every length to
//            100 bytes, and that a note changed anywhere, or opened with another key, is refused
//   code     codes read back to their secret, in any case and with or without dashes; 0/O/1/I and the wrong length
//            are not codes; one letter changed is a typo nearly always; each secret its own room key
//   ntfy     the note out of ntfy's JSON lines: messages only
//   seal     a room's packets (seal.h): each size there and back; one changed anywhere, under another key, cut short,
//            sent twice, its sender's own, or too far behind is refused, and one a little behind is not; the key as text
//   socket   a sealed socket (udp.h): what it sends is unreadable on the network; of what is sent to it, only sealed
//            packets and those let by in the clear come out, and the rest doesn't end the wait; a move takes the key
//
// Run with no arguments for all of them, or name some. Exit code 0 when all pass.
#include <cstdio>
#include <cstring>
#include <functional>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "../mailbox.h"
#include "../room_code.h"
#include "../seal.h"
#include "../udp.h"

using namespace netplay;

namespace {

int failures = 0;

#define CHECK(cond, ...)                                    \
    do {                                                    \
        if (!(cond)) {                                      \
            std::printf("  FAILED: %s: ", #cond);           \
            std::printf(__VA_ARGS__);                       \
            std::printf("\n");                              \
            failures++;                                     \
        }                                                   \
    } while (0)

std::vector<uint8_t> hex(const char* s) {
    std::vector<uint8_t> out;
    for (size_t i = 0; s[i] && s[i + 1]; i += 2) {
        unsigned v = 0;
        std::sscanf(s + i, "%2x", &v);
        out.push_back(uint8_t(v));
    }
    return out;
}

std::string to_hex(const uint8_t* p, size_t n) {
    std::string s;
    char b[3];
    for (size_t i = 0; i < n; i++) {
        std::snprintf(b, sizeof b, "%02x", p[i]);
        s += b;
    }
    return s;
}

void gcm() {
    // The GCM spec (McGrew and Viega, "The Galois/Counter Mode of Operation"), test cases 13-15: 256-bit keys, 96-bit
    // IVs, no associated data.
    struct Case {
        const char *key, *iv, *pt, *ct, *tag;
    } cases[] = {
        {"0000000000000000000000000000000000000000000000000000000000000000", "000000000000000000000000", "", "",
         "530f8afbc74536b9a963b4f1c4cb738b"},
        {"0000000000000000000000000000000000000000000000000000000000000000", "000000000000000000000000",
         "00000000000000000000000000000000", "cea7403d4d606b6e074ec5d3baf39d18", "d0d1c8a799996bf0265b98b5d48ab919"},
        {"feffe9928665731c6d6a8f9467308308feffe9928665731c6d6a8f9467308308", "cafebabefacedbaddecaf888",
         "d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a721c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de6"
         "57ba637b391aafd255",
         "522dc1f099567d07f47f37a32a84427d643a8cdcbfe5c0c97598a2bd2555d1aa8cb08e48590dbb3da7b08b1056828838c5f61e6393ba7a"
         "0abcc9f662898015ad",
         "b094dac5d93471bdec1a502270e3cc6c"},
    };
    for (const Case& c : cases) {
        auto key = hex(c.key), iv = hex(c.iv), pt = hex(c.pt);
        std::vector<uint8_t> ct(pt.size() + 1), back(pt.size() + 1);
        uint8_t tag[16];
        aes256gcm_seal(key.data(), iv.data(), pt.data(), pt.size(), ct.data(), tag);
        CHECK(to_hex(ct.data(), pt.size()) == c.ct, "ciphertext %s, wanted %s", to_hex(ct.data(), pt.size()).c_str(),
              c.ct);
        CHECK(to_hex(tag, 16) == c.tag, "tag %s, wanted %s", to_hex(tag, 16).c_str(), c.tag);
        CHECK(aes256gcm_open(key.data(), iv.data(), ct.data(), pt.size(), tag, back.data()) &&
                  std::memcmp(back.data(), pt.data(), pt.size()) == 0,
              "opening test vector %s", c.tag);
    }

    std::mt19937 rng(7);
    uint8_t key[32], other[32], nonce[12];
    for (auto& b : key) b = uint8_t(rng());
    std::memcpy(other, key, 32);
    other[31] ^= 1;
    for (size_t n = 0; n <= 100; n++) {
        for (auto& b : nonce) b = uint8_t(rng());
        std::vector<uint8_t> pt(n), ct(n + 1), back(n + 1, 0xAA);
        for (auto& b : pt) b = uint8_t(rng());
        uint8_t tag[16];
        aes256gcm_seal(key, nonce, pt.data(), n, ct.data(), tag);
        CHECK(aes256gcm_open(key, nonce, ct.data(), n, tag, back.data()) && std::memcmp(back.data(), pt.data(), n) == 0,
              "round trip of %zu bytes", n);
        CHECK(!aes256gcm_open(other, nonce, ct.data(), n, tag, back.data()), "%zu bytes opened with another key", n);
        uint8_t bad[16];
        std::memcpy(bad, tag, 16);
        bad[n % 16] ^= 0x10;
        CHECK(!aes256gcm_open(key, nonce, ct.data(), n, bad, back.data()), "%zu bytes with a changed tag", n);
        if (n) {
            ct[n / 2] ^= 1;
            CHECK(!aes256gcm_open(key, nonce, ct.data(), n, tag, back.data()), "%zu bytes, one bit changed", n);
            ct[n / 2] ^= 1;
        }
        nonce[0] ^= 1;
        CHECK(!aes256gcm_open(key, nonce, ct.data(), n, tag, back.data()), "%zu bytes under another nonce", n);
    }
}

void code() {
    std::mt19937 rng(11);
    std::set<uint64_t> keys;
    int typos = 0, caught = 0;
    const char alphabet[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
    for (int i = 0; i < 2000; i++) {
        RoomSecret s;
        for (auto& b : s) b = uint8_t(rng());
        std::string text = room_code_text(s);
        CHECK(text.size() == 14 && text[4] == '-' && text[9] == '-', "code %s", text.c_str());
        RoomSecret back{};
        CHECK(read_room_code(text, back) == CodeRead::Ok && back == s, "%s read back", text.c_str());
        std::string loose;
        for (char c : text) {
            if (c != '-') loose += char(c >= 'A' && c <= 'Z' ? c + 32 : c);
        }
        loose = " " + loose.substr(0, 6) + " " + loose.substr(6) + "\n";
        back = {};
        CHECK(read_room_code(loose, back) == CodeRead::Ok && back == s, "\"%s\" read back", loose.c_str());
        keys.insert(room_code_key(s));

        // One letter changed to another of the alphabet.
        std::string t = text;
        size_t at = size_t(rng() % 14);
        if (t[at] == '-') at++;
        char was = t[at];
        do t[at] = alphabet[rng() % 32];
        while (t[at] == was);
        RoomSecret got{};
        CodeRead r = read_room_code(t, got);
        typos++;
        if (r == CodeRead::Typo) caught++;
        else CHECK(r == CodeRead::Ok && got != s, "%s changed to %s", text.c_str(), t.c_str());
    }
    CHECK(keys.size() == 2000, "%zu room keys for 2000 secrets", keys.size());
    // The 4-bit check misses one change in 16, give or take.
    CHECK(caught * 100 >= typos * 88, "%d of %d one-letter typos caught", caught, typos);
    std::printf("  %d of %d one-letter typos caught\n", caught, typos);

    RoomSecret s{};
    CHECK(read_room_code("K7PM-4XQ2-HT9", s) == CodeRead::NotACode, "11 letters");
    CHECK(read_room_code("K7PM-4XQ2-HT9CC", s) == CodeRead::NotACode, "13 letters");
    CHECK(read_room_code("K7PM-4XQ2-HT9!", s) == CodeRead::NotACode, "a !");
    CHECK(read_room_code("192.168.1.2:9", s) == CodeRead::NotACode, "an address");
    CHECK(read_room_code("K7PM-4XQ2-HT0C", s) == CodeRead::Typo, "a 0");
    CHECK(read_room_code("K7PM-4XQ2-HTIC", s) == CodeRead::Typo, "an I");
    CHECK(code_read_why(CodeRead::Typo, "x").find("mistake") != std::string::npos, "the typo's sentence");
}

void ntfy() {
    std::string id, msg;
    CHECK(mailbox_parse_line(R"({"id":"aB3dE","time":1765000000,"expires":1765043200,"event":"message","topic":)"
                             R"("mpnet-0011","message":"Zm9v-_x"})",
                             id, msg) &&
              id == "aB3dE" && msg == "Zm9v-_x",
          "a message: id %s, message %s", id.c_str(), msg.c_str());
    CHECK(mailbox_parse_line(R"({"event": "message", "id": "q", "message": "abc"})", id, msg) && id == "q" &&
              msg == "abc",
          "spaced JSON: %s", msg.c_str());
    // A note of ours is base64url, which JSON never escapes: a message with an escape is someone else's.
    // In a variable: MSVC 19.44 cannot stringize a raw string holding \" in CHECK's #cond.
    const char* escaped = R"({"event":"message","id":"q","message":"a\"b"})";
    CHECK(!mailbox_parse_line(escaped, id, msg), "an escape");
    CHECK(!mailbox_parse_line(R"({"id":"x","time":1,"event":"open","topic":"t"})", id, msg), "open");
    CHECK(!mailbox_parse_line(R"({"id":"x","time":1,"event":"keepalive","topic":"t"})", id, msg), "keepalive");
    CHECK(!mailbox_parse_line("", id, msg), "an empty line");
    CHECK(!mailbox_parse_line("not json", id, msg), "not JSON");
}

SealKey a_key(uint8_t first) {
    SealKey k;
    for (size_t i = 0; i < k.size(); i++) k[i] = uint8_t(first + i);
    return k;
}

void seal() {
    PacketSeal a(a_key(1), nullptr), b(a_key(1), nullptr), stranger(a_key(2), nullptr);
    std::vector<uint8_t> in(1400), sealed(PacketSeal::MAX_SEALED), out(PacketSeal::MAX_SEALED);
    std::mt19937 rng(5);
    for (auto& x : in) x = uint8_t(rng());
    for (size_t n : {1, 15, 16, 17, 33, 300, 1368, 1400}) {
        const size_t m = a.seal(in.data(), n, sealed.data());
        CHECK(m == n + PacketSeal::OVERHEAD, "%zu bytes sealed in %zu", n, m);
        for (size_t at = 0; at < m; at += m < 100 ? 1 : 37) {
            sealed[at] ^= 4;
            CHECK(b.open(sealed.data(), m, out.data()) == 0, "%zu bytes, byte %zu changed", n, at);
            sealed[at] ^= 4;
        }
        CHECK(b.open(sealed.data(), m - 1, out.data()) == 0, "%zu bytes cut short", n);
        CHECK(stranger.open(sealed.data(), m, out.data()) == 0, "%zu bytes opened with another key", n);
        CHECK(a.open(sealed.data(), m, out.data()) == 0, "%zu bytes taken by their own sender", n);
        CHECK(b.open(sealed.data(), m, out.data()) == n && std::memcmp(out.data(), in.data(), n) == 0, "%zu bytes", n);
        CHECK(b.open(sealed.data(), m, out.data()) == 0, "%zu bytes taken twice", n);
    }
    CHECK(a.seal(in.data(), 0, sealed.data()) == 0, "nothing sealed");
    std::vector<uint8_t> big(PacketSeal::MAX_SEALED);
    CHECK(a.seal(big.data(), big.size() - PacketSeal::OVERHEAD + 1, sealed.data()) == 0, "too much sealed");

    // in any order: every packet once, back to WINDOW behind the newest
    std::vector<std::vector<uint8_t>> sent;
    for (uint32_t i = 0; i < 5000; i++) {
        std::vector<uint8_t> p(4 + PacketSeal::OVERHEAD);
        a.seal((const uint8_t*)&i, 4, p.data());
        sent.push_back(p);
    }
    auto takes = [&](size_t i) { return b.open(sent[i].data(), sent[i].size(), out.data()) == 4; };
    const size_t W = size_t(PacketSeal::WINDOW);
    CHECK(takes(2000) && takes(2000 - W + 1) && !takes(2000 - W), "the window's end");
    for (size_t at = 1500; at < 3000; at += 50) {  // fifties, each backwards, and all of them twice
        for (size_t i = 50; i-- > 0;) {
            if (at + i != 2000) CHECK(takes(at + i), "packet %zu, out of order", at + i);
        }
        for (size_t i = 0; i < 50; i++) CHECK(!takes(at + i), "packet %zu again", at + i);
    }
    CHECK(takes(4999) && !takes(4999) && !takes(2999) && takes(4999 - W + 1) && takes(4998), "a jump past the window");
    // other senders come, one at a time: this one, heard all along, is still known
    for (int i = 0; i < 100; i++) {
        PacketSeal other(a_key(1), nullptr);
        const size_t m = other.seal(in.data(), 20, sealed.data());
        CHECK(b.open(sealed.data(), m, out.data()) == 20 && b.open(sealed.data(), m, out.data()) == 0, "sender %d", i);
        CHECK(takes(size_t(4100 + i)) && !takes(4999), "the first sender, after %d others", i);
    }

    SealKey k{};
    const std::string text = seal_key_text(a_key(0xF0));
    CHECK(text.size() == 64 && text.rfind("f0f1f2", 0) == 0, "%s", text.c_str());
    CHECK(parse_seal_key(text, k) && k == a_key(0xF0), "a key's text read back");
    std::string upper = text;
    upper[0] = 'F';
    for (const std::string& bad : {std::string(), text.substr(1), text + "0", upper, std::string(64, '0')}) {
        CHECK(!parse_seal_key(bad, k), "\"%s\" read as a key", bad.c_str());
    }

    // what it costs: shown, not checked
    for (size_t n : {150, 1368}) {
        const int64_t t = now_us();
        for (int i = 0; i < 2000; i++) b.open(sealed.data(), a.seal(in.data(), n, sealed.data()), out.data());
        std::printf("  %zu bytes sealed and opened in %.1f us\n", n, double(now_us() - t) / 2000);
    }
}

void socket_sealed() {
    auto in_clear = [](const uint8_t* p, size_t n) { return n == 3 && p[0] == 'o'; };
    UdpSocket a, b, plain;
    CHECK(a.open(0) && b.open(0) && plain.open(0), "three sockets");
    auto at = [](const UdpSocket& s) { return Addr{0x7F000001u, s.local_addr().port}; };
    a.seal(a_key(1), in_clear);
    b.seal(a_key(1), in_clear);
    CHECK(a.seal_key() == a_key(1) && plain.seal_key() == no_seal, "the sockets' keys");
    const std::string word = "MPLB the host's address is 203.0.113.9";
    uint8_t buf[2048];
    Addr from;
    auto got = [&](UdpSocket& s, int ms) {
        const int n = s.recv_from(buf, sizeof buf, from, ms);
        return n < 0 ? std::string("error") : std::string((const char*)buf, size_t(n));
    };
    CHECK(a.send_to(at(b), word.data(), word.size()), "sent");
    CHECK(got(b, 1000) == word && from == at(a), "sealed to sealed");
    a.send_to(at(plain), word.data(), word.size());
    std::string wire = got(plain, 1000);
    CHECK(wire.size() == word.size() + PacketSeal::OVERHEAD && wire.rfind("MPSL", 0) == 0, "%zu bytes", wire.size());
    for (size_t i = 0; i + 4 <= word.size(); i++) {
        CHECK(wire.find(word.substr(i, 4)) == std::string::npos, "\"%s\" in the clear", word.substr(i, 4).c_str());
    }
    a.send_to(at(plain), "old", 3);
    CHECK(got(plain, 1000) == "old", "let by on the way out");
    plain.send_to(at(a), "old", 3);
    CHECK(got(a, 1000) == "old" && from == at(plain), "let by on the way in");

    // packets in the clear, and one of the network's own sent on, don't end the wait for a sealed one
    std::thread late([&] {
        for (int i = 0; i < 5; i++) plain.send_to(at(b), word.data(), word.size());
        plain.send_to(at(b), wire.data(), wire.size());
        plain.send_to(at(b), wire.data(), wire.size());
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        a.send_to(at(b), "last", 4);
    });
    CHECK(got(b, 2000) == word, "a sealed packet is taken, whoever brings it");
    CHECK(got(b, 2000) == "last", "once");
    late.join();
    int64_t t = now_ms();
    plain.send_to(at(b), word.data(), word.size());
    CHECK(got(b, 100).empty() && now_ms() - t >= 90, "nothing came, after %lld ms", (long long)(now_ms() - t));

    UdpSocket moved = std::move(a);
    CHECK(moved.seal_key() == a_key(1) && a.seal_key() == no_seal, "moved, key and all");
    UdpSocket again;
    again = std::move(moved);
    again.send_to(at(b), "moved", 5);
    CHECK(got(b, 1000) == "moved", "sealed after the moves");
    again.close();
    CHECK(again.seal_key() == no_seal, "closed");
}

}  // namespace

int main(int argc, char** argv) {
    struct Test {
        const char* name;
        std::function<void()> run;
    } tests[] = {{"gcm", gcm}, {"code", code}, {"ntfy", ntfy}, {"seal", seal}, {"socket", socket_sealed}};
    for (const Test& t : tests) {
        bool wanted = argc < 2;
        for (int i = 1; i < argc; i++) wanted |= std::strcmp(argv[i], t.name) == 0;
        if (!wanted) continue;
        int before = failures;
        std::printf("%s\n", t.name);
        t.run();
        std::printf("  %s\n", failures == before ? "ok" : "FAILED");
    }
    std::printf(failures ? "netplay_room_code: %d failed\n" : "netplay_room_code: all passed\n", failures);
    return failures ? 1 : 0;
}
