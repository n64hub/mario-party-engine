// The room's mailbox: short encrypted notes through a public ntfy server (https://ntfy.sh by default), which is how
// the two sides of a hole punch swap their lines (punch.h, encode) when a player joins by room code (room_code.h).
//
// Both sides derive everything from the room's secret (the room code): the mailbox's name, the ntfy "topic", is a hash
// of the secret, so it means nothing to anyone without the code, and every note is sealed with AES-256-GCM under a key
// that is another hash of it, with a fresh random nonce, and checked when it arrives: a note from anyone without the
// secret fails the check and is dropped. The server holds only unreadable bytes under a meaningless name; it sees each
// PC's internet address when it connects, as any website does. ntfy keeps notes 12 hours at most.
//
// Reading is one long-lived HTTPS request (GET <server>/<topic>/json?since=all: the notes already there, then each new
// one as it comes) on a thread of its own; a note is one POST. The HTTP is the system's: WinHTTP on Windows, libcurl
// (loaded when first needed, so the program runs without it until a room code is used) elsewhere. A page (Emscripten)
// can't read a request as it comes from a worker: it asks every second instead (XMLHttpRequest, ntfy's poll=1).
//
// After drwienerful's mailbox.c (mario-party-netplay-handover, Copyright (C) 2026 drwienerful, GPL-3.0-or-later): the
// same scheme (topic and key from the secret, sealed notes, one stream to read), written for the engine. The AES-GCM is
// written here from NIST SP 800-38D and FIPS 197, so no crypto library is needed.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace netplay {

// AES-256-GCM with a 12-byte nonce and a 16-byte tag, no associated data. open() is false when the tag does not match
// (another key, or damaged), and writes nothing then.
void aes256gcm_seal(const uint8_t key[32], const uint8_t nonce[12], const uint8_t* in, size_t n, uint8_t* out,
                    uint8_t tag[16]);
bool aes256gcm_open(const uint8_t key[32], const uint8_t nonce[12], const uint8_t* in, size_t n, const uint8_t tag[16],
                    uint8_t* out);

// The server: MPNET_MAILBOX, or https://ntfy.sh. http:// is allowed (a local stand-in, for tests). "off": none, and
// room codes are not offered. A page has none unless MPNET_MAILBOX names one: ntfy.sh refuses notes from pages.
std::string mailbox_server();

// The note's text out of one line of ntfy's JSON stream (an "event":"message" line), and its id; false for others
// (open, keepalive) or anything it can't read.
bool mailbox_parse_line(std::string_view line, std::string& id, std::string& message);

class Mailbox {
public:
    // Starts reading the mailbox of this secret (any bytes: the room code's 7) on `server`.
    Mailbox(const uint8_t* secret, size_t size, std::string server);
    // Returns at once; reading stops at once on Windows, within a second elsewhere, and a program that ends before that
    // waits for it.
    ~Mailbox();
    Mailbox(const Mailbox&) = delete;
    Mailbox& operator=(const Mailbox&) = delete;

    // Seals and sends one note (at most 3000 bytes). Blocks up to timeout_ms; false with why when it was not taken.
    bool post(std::string_view text, std::string& why, int timeout_ms = 8000);
    // The next note that came, in the order they came (each one once): false when none came within timeout_ms.
    bool take(std::string& text, int timeout_ms);
    // Why reading fails, while it does ("" when it reads, or hasn't failed yet).
    std::string trouble() const;

    const std::string& topic() const;

    struct State;

private:
    std::shared_ptr<State> s_;
};

}  // namespace netplay
