// Room codes (room_code.h) and the mailbox's sealing and reading (mailbox.h), with no network. Checks:
//   gcm      AES-256-GCM against NIST's test vectors (the GCM spec's test cases 13-15), a round trip of every length to
//            100 bytes, and that a note changed anywhere, or opened with another key, is refused
//   code     codes read back to their secret, in any case and with or without dashes; 0/O/1/I and the wrong length
//            are not codes; one letter changed is a typo nearly always; each secret its own room key
//   ntfy     the note out of ntfy's JSON lines: messages only
//
// Run with no arguments for all of them, or name some. Exit code 0 when all pass.
#include <cstdio>
#include <cstring>
#include <functional>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "../mailbox.h"
#include "../room_code.h"
#include "../seal.h"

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

}  // namespace

int main(int argc, char** argv) {
    struct Test {
        const char* name;
        std::function<void()> run;
    } tests[] = {{"gcm", gcm}, {"code", code}, {"ntfy", ntfy}};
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
