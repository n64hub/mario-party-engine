// room_code.h says what this is.
#include "room_code.h"

#include "mailbox.h"
#include "sha256.h"
#include "stun.h"  // random_bytes
#include "upnp.h"
#include "webrtc.h"

#include <cstdlib>
#include <cstring>
#include <set>
#include <thread>

namespace netplay {

namespace {

const char kAlphabet[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";  // 32: no 0, O, 1 or I
constexpr int kChars = 12;

uint32_t check_of(const RoomSecret& s) { return sha256(s.data(), s.size())[0] & 15u; }

std::array<uint8_t, 32> derive(const RoomSecret& s, const char* label) {
    std::string b(s.begin(), s.end());
    b += label;
    return sha256(b.data(), b.size());
}

// What the two sides put in the mailbox: "h <line>" from the host, "g <line>" from each guest.
[[maybe_unused]] std::string note(char who, const Candidates& c) { return std::string(1, who) + " " + encode(c); }
// What a room by code sends in the clear: the punch's probes, which carry only the two lines' nonces.
// The host's socket also lets by an older game's packets and the answer that tells it to update (Lobby): such a game
// has no key.
[[maybe_unused]] bool host_in_clear(const uint8_t* p, size_t n) { return punch_is_probe(p, n) || older_lobby_packet(p, n); }
[[maybe_unused]] bool read_note(const std::string& text, char who, Candidates& c) {
    return text.size() > 2 && text[0] == who && text[1] == ' ' && decode(std::string_view(text).substr(2), c);
}

std::string mailbox_why(const std::string& server, const std::string& detail) {
#ifdef __EMSCRIPTEN__
    return "The room's mailbox (" + server + ") can't be reached: " + detail + ".";  // a page has no other way in
#else
    return "The room's mailbox (" + server + ") can't be reached: " + detail +
           ". Host or join by address instead.";
#endif
}

// The room code's side of the host's room: the mailbox, read on the room's thread, and the punches to each guest.
struct HostSide {
    Mailbox mailbox;
    PunchHost punches;
    bool told_older = false;  // the line an older game can read is in the mailbox
    HostSide(const RoomSecret& s, const std::string& server, Candidates mine, PunchOptions opt)
        : mailbox(s.data(), s.size(), server), punches(std::move(mine), opt) {}
};

}  // namespace

RoomSecret new_room_secret() {
    RoomSecret s;
    random_bytes(s.data(), s.size());
    return s;
}

std::string room_code_text(const RoomSecret& secret) {
    uint64_t v = 0;
    for (uint8_t b : secret) v = v << 8 | b;
    v = v << 4 | check_of(secret);
    std::string out;
    for (int c = 0; c < kChars; c++) {
        if (c && c % 4 == 0) out += '-';
        out += kAlphabet[v >> (5 * (kChars - 1 - c)) & 31];
    }
    return out;
}

CodeRead read_room_code(std::string_view text, RoomSecret& secret) {
    std::string c;
    for (char ch : text) {
        if (ch == '-' || ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '"' || ch == '\'') continue;
        if (ch >= 'a' && ch <= 'z') ch = char(ch - 32);
        if (!((ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'Z'))) return CodeRead::NotACode;
        c += ch;
    }
    if (c.size() != size_t(kChars)) return CodeRead::NotACode;
    uint64_t v = 0;
    for (char ch : c) {
        const char* p = strchr(kAlphabet, ch);
        if (!p) return CodeRead::Typo;  // 0, O, 1 or I
        v = v << 5 | uint64_t(p - kAlphabet);
    }
    RoomSecret s;
    for (int i = int(kRoomSecret) - 1; i >= 0; i--) s[size_t(i)] = uint8_t(v >> (4 + 8 * (kRoomSecret - 1 - size_t(i))));
    if (check_of(s) != (v & 15)) return CodeRead::Typo;
    secret = s;
    return CodeRead::Ok;
}

std::string code_read_why(CodeRead r, std::string_view text) {
    if (r == CodeRead::Typo)
        return "\"" + std::string(text) + "\" has a mistake in it: check it against the host's room code.";
    return "\"" + std::string(text) + "\" isn't a room code: one is 12 letters and digits, like K7PM-4XQ2-HT9C.";
}

uint64_t room_code_key(const RoomSecret& secret) {
    auto h = derive(secret, "mpnet-key");
    uint64_t k = 0;
    for (int i = 0; i < 8; i++) k = k << 8 | h[size_t(i)];
    return k;
}

RoomCodeOptions room_code_options() {
    RoomCodeOptions o;
    o.mailbox = mailbox_server();
    if (const char* env = std::getenv("MPNET_STUN"); env && *env) {
        std::string list = env;
        size_t at = 0;
        while (at <= list.size()) {
            size_t end = list.find(',', at);
            if (end == std::string::npos) end = list.size();
            std::string one = list.substr(at, end - at);
            size_t colon = one.rfind(':');
            Addr a;
            if (colon != std::string::npos &&
                resolve(one.substr(0, colon).c_str(), uint16_t(std::atoi(one.c_str() + colon + 1)), a))
                o.gather.stun_servers.push_back(a);
            at = end + 1;
        }
    }
#ifndef __EMSCRIPTEN__
    if (const char* env = std::getenv("MPNET_IPV6"); env && *env) {
        Addr a;
        if (std::strcmp(env, "0") == 0) {
            o.gather.ipv6 = false;
        } else if (parse_addr("[" + std::string(env) + "]:1", a)) {
            a.port = 0;
            o.gather.ip6 = a;
        }
    }
    o.gather.router_ip = router_internet_ip;
#endif
    return o;
}

#ifdef __EMSCRIPTEN__
// A page (webrtc.h): each guest posts "o <nonce> <its offer>", the host "a <nonce> <its answer>" to it, and the browsers
// connect. The host's first note, "h", only shows the mailbox takes notes before the code is shown.

namespace {

struct WebHostSide {
    Mailbox mailbox;
    std::set<std::string> answered;  // the guests' nonces (a note is read once, but a guest may post again)
    WebHostSide(const RoomSecret& s, const std::string& server) : mailbox(s.data(), s.size(), server) {}
};

// "<who> <nonce> <sdp>"
bool read_web_note(const std::string& text, char who, std::string& nonce, std::string& sdp) {
    if (text.size() < 4 || text[0] != who || text[1] != ' ') return false;
    size_t sp = text.find(' ', 2);
    if (sp == std::string::npos || sp == 2 || sp > 40) return false;
    nonce = text.substr(2, sp - 2);
    sdp = text.substr(sp + 1);
    return !sdp.empty();
}

std::string no_way_through(const std::string& detail) {
    return "Couldn't connect to the host: " + detail +
           ". A strict router or firewall on either side can stop browsers reaching each other.";
}

}  // namespace

std::unique_ptr<Lobby> host_by_code(LobbyOptions options, std::string& code, std::string& why,
                                    const RoomCodeOptions& opt) {
    if (opt.mailbox.empty()) {
        why = "Room codes are off: no mailbox is set (MPNET_MAILBOX).";
        return nullptr;
    }
    UdpSocket sock;
    sock.open(0);
    RoomSecret secret = new_room_secret();
    auto side = std::make_shared<WebHostSide>(secret, opt.mailbox);
    std::string detail;
    if (!side->mailbox.post("h", detail)) {
        why = mailbox_why(opt.mailbox, detail);
        return nullptr;
    }
    code = room_code_text(secret);
    options.key = room_code_key(secret);
    const intptr_t handle = sock.native();
    options.tick = [side, handle](UdpSocket&) {
        std::string text, nonce, sdp;
        while (side->mailbox.take(text, 0)) {
            if (!read_web_note(text, 'o', nonce, sdp) || !side->answered.insert(nonce).second) continue;
            // gathering takes up to seconds: not on the room's thread, whose pings must go on time
            std::thread([side, handle, nonce, sdp] {
                int peer = 0;
                std::string answer, why;
                if (rtc::answer(handle, sdp, peer, answer, why)) side->mailbox.post("a " + nonce + " " + answer, why);
            }).detach();
        }
    };
    return Lobby::host(std::move(sock), std::move(options));
}

std::unique_ptr<Lobby> join_by_code(const std::string& code, LobbyOptions options, std::string& why,
                                    const RoomCodeOptions& opt) {
    RoomSecret secret;
    CodeRead r = read_room_code(code, secret);
    if (r != CodeRead::Ok) {
        why = code_read_why(r, code);
        return nullptr;
    }
    if (opt.mailbox.empty()) {
        why = "Room codes are off: no mailbox is set (MPNET_MAILBOX).";
        return nullptr;
    }
    UdpSocket sock;
    sock.open(0);
    int peer = 0;
    std::string offer, detail;
    if (!rtc::offer(sock, peer, offer, detail)) {
        why = "This browser couldn't start a connection: " + detail + ".";
        return nullptr;
    }
    uint8_t nb[8];
    random_bytes(nb, sizeof nb);
    std::string nonce;
    for (uint8_t b : nb) nonce += "0123456789abcdef"[b >> 4], nonce += "0123456789abcdef"[b & 15];
    Mailbox mailbox(secret.data(), secret.size(), opt.mailbox);
    if (!mailbox.post("o " + nonce + " " + offer, detail)) {
        why = mailbox_why(opt.mailbox, detail);
        return nullptr;
    }
    const int64_t until = now_ms() + opt.host_line_ms;
    std::string answer;
    bool found = false;
    while (!found && now_ms() < until) {
        std::string text, their_nonce;
        if (mailbox.take(text, 250)) found = read_web_note(text, 'a', their_nonce, answer) && their_nonce == nonce;
    }
    if (!found) {
        std::string trouble = mailbox.trouble();
        why = !trouble.empty() ? mailbox_why(opt.mailbox, trouble)
                               : "No room with the code " + room_code_text(secret) +
                                     " is open: the host may have closed it, or the code is another one.";
        return nullptr;
    }
    if (!rtc::take_answer(peer, answer, detail) || !rtc::wait_open(peer, detail, opt.punch.timeout_ms)) {
        why = no_way_through(detail);
        return nullptr;
    }
    options.key = room_code_key(secret);
    return Lobby::join(std::move(sock), rtc::peer_addr(peer), std::move(options));
}

#else  // the desktop: the hole punch

std::unique_ptr<Lobby> host_by_code(LobbyOptions options, std::string& code, std::string& why,
                                    const RoomCodeOptions& opt) {
    if (opt.mailbox.empty()) {
        why = "Room codes are off (MPNET_MAILBOX=off). Host by address instead.";
        return nullptr;
    }
    UdpSocket sock;
    if (!sock.open(0)) {
        why = "No network socket could be opened.";
        return nullptr;
    }
    Candidates mine = gather(sock, opt.gather);
    random_bytes(mine.seal.data(), mine.seal.size());
    RoomSecret secret = new_room_secret();
    auto side = std::make_shared<HostSide>(secret, opt.mailbox, mine, opt.punch);
    std::string detail;
    if (!side->mailbox.post(note('h', mine), detail)) {
        why = mailbox_why(opt.mailbox, detail);
        return nullptr;
    }
    code = room_code_text(secret);
    options.key = room_code_key(secret);
    options.tick = [side, mine](UdpSocket& s) {
        std::string text;
        Candidates guest;
        while (side->mailbox.take(text, 0)) {
            if (!read_note(text, 'g', guest)) continue;
            // An older game reads only a version 1 line, and would say there is no room: it gets one, and the room
            // then tells it to update (Lobby). Posting can take seconds: not on the room's thread.
            if (guest.version == 1 && !side->told_older) {
                side->told_older = true;
                Candidates old = mine;
                old.version = 1;
                old.seal = no_seal;
                std::thread([side, old] {
                    std::string detail;
                    side->mailbox.post(note('h', old), detail);
                }).detach();
            }
            side->punches.add(guest);
        }
        side->punches.tick(s);
    };
    options.other = [side](UdpSocket& s, const uint8_t* p, size_t n, Addr from) { side->punches.take(s, p, n, from); };
    options.also_at = [side](Addr guest) { return side->punches.also_at(guest); };
    sock.seal(mine.seal, host_in_clear);
    return Lobby::host(std::move(sock), std::move(options));
}

std::unique_ptr<Lobby> join_by_code(const std::string& code, LobbyOptions options, std::string& why,
                                    const RoomCodeOptions& opt) {
    RoomSecret secret;
    CodeRead r = read_room_code(code, secret);
    if (r != CodeRead::Ok) {
        why = code_read_why(r, code);
        return nullptr;
    }
    if (opt.mailbox.empty()) {
        why = "Room codes are off (MPNET_MAILBOX=off). Join by the host's address instead.";
        return nullptr;
    }
    UdpSocket sock;
    if (!sock.open(0)) {
        why = "No network socket could be opened.";
        return nullptr;
    }
    Candidates mine = gather(sock, opt.gather), host;
    Mailbox mailbox(secret.data(), secret.size(), opt.mailbox);
    std::string detail;
    if (!mailbox.post(note('g', mine), detail)) {
        why = mailbox_why(opt.mailbox, detail);
        return nullptr;
    }
    const int64_t until = now_ms() + opt.host_line_ms;
    bool found = false;
    while (!found && now_ms() < until) {
        std::string text;
        if (!mailbox.take(text, 250)) continue;
        found = read_note(text, 'h', host);
        // The host's first line is its own version's. (One in version 1 beside it is for an older guest.)
        const int version = text.rfind("h ", 0) == 0 ? line_version(std::string_view(text).substr(2)) : 0;
        if (found ? host.version < mine.version : version > mine.version) {
            why = found ? "The host's game is an older version than yours. You both need the same one: ask the host to "
                          "update."
                        : "The host's game is a newer version than yours. You both need the same one: update yours.";
            return nullptr;
        }
    }
    if (!found) {
        std::string trouble = mailbox.trouble();
        why = !trouble.empty() ? mailbox_why(opt.mailbox, trouble)
                               : "No room with the code " + room_code_text(secret) +
                                     " is open: the host may have closed it, or the code is another one.";
        return nullptr;
    }
    if (host.seal == no_seal) {  // never a room in the clear
        why = "The host's game sent no key for the room. Ask the host to open a new room.";
        return nullptr;
    }
    sock.seal(host.seal, punch_is_probe);
    PunchResult res = punch(sock, mine, host, opt.punch);
    if (!res.ok) {
        why = res.why;
        return nullptr;
    }
    options.key = room_code_key(secret);
    options.other = [mine, host](UdpSocket& s, const uint8_t* p, size_t n, Addr from) {
        punch_answer_late(s, p, n, from, mine, host);
    };
    return Lobby::join(std::move(sock), res.peer, std::move(options));
}

#endif  // __EMSCRIPTEN__

}  // namespace netplay
