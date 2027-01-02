// Online play's room: lobby.h says what it is and how its packets look.
//
// From drwienerful's mario-party-netplay-handover (docs/netplay-ui.md, docs/netplay-lobby-v2.md), Copyright (C) 2026
// drwienerful, GPL-3.0-or-later. The protocol is new.
#include "lobby.h"
#include "punch.h"
#include "sha256.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <random>
#include <thread>

namespace netplay {

namespace {

constexpr uint32_t MAGIC = 0x424C504Du;  // "MPLB"
// 2: the cookie, and the guest's id back in ROOM and BYE; 3: LINK, the guests' own links; 4: IPv6, and several addresses
// for a guest
constexpr uint8_t VERSION = 4;
constexpr uint8_t OLDEST_TOLD = 2;  // an older game from this version on can read why it isn't let in
enum Type : uint8_t { HI = 1, SET, ROOM, BYE, COOKIE, LINK };
constexpr size_t MAX_PACKET = 1400;
constexpr size_t SET_PIECE = 1100;
constexpr size_t MAX_SET = 64 * 1024;
constexpr size_t MAX_NAME = 24;
constexpr size_t MAX_LINES_BYTES = 900;
constexpr int64_t TICK_MS = 100;
constexpr size_t LINK_SIZE = 16 + 8 + 2;   // the head, the pair's secret, the two seats
constexpr size_t MAX_ADDRS = 3;            // a guest's addresses in another's ROOM
constexpr int64_t LINK_HEARD_MS = 1000;    // a guest heard from this recently is linked to
constexpr int64_t LINK_WAIT_MS = 2000;     // two guests in the room this long without a link: through the host

struct Writer {
    std::vector<uint8_t> b;
    void u8(uint8_t v) { b.push_back(v); }
    void u16(uint16_t v) { u8(uint8_t(v)); u8(uint8_t(v >> 8)); }
    void u32(uint32_t v) { u16(uint16_t(v)); u16(uint16_t(v >> 16)); }
    void u64(uint64_t v) { u32(uint32_t(v)); u32(uint32_t(v >> 32)); }
    void bytes(const void* p, size_t n) { b.insert(b.end(), (const uint8_t*)p, (const uint8_t*)p + n); }
    void text(const std::string& s, size_t max) {
        size_t n = std::min(s.size(), std::min<size_t>(max, 255));
        u8(uint8_t(n));
        bytes(s.data(), n);
    }
};

struct Reader {
    const uint8_t* p;
    size_t n, at = 0;
    bool bad = false;
    Reader(const uint8_t* p, size_t n) : p(p), n(n) {}
    bool need(size_t k) {
        if (bad || n - at < k) {
            bad = true;
            return false;
        }
        return true;
    }
    uint8_t u8() { return need(1) ? p[at++] : 0; }
    uint16_t u16() { uint16_t lo = u8(); return uint16_t(lo | u8() << 8); }
    uint32_t u32() { uint32_t lo = u16(); return lo | uint32_t(u16()) << 16; }
    uint64_t u64() { uint64_t lo = u32(); return lo | uint64_t(u32()) << 32; }
    std::string text() {
        size_t k = u8();
        if (!need(k)) return {};
        std::string s((const char*)p + at, k);
        at += k;
        return s;
    }
    const uint8_t* take(size_t k) {
        if (!need(k)) return nullptr;
        const uint8_t* q = p + at;
        at += k;
        return q;
    }
};

// A name as the others see it: printable, trimmed, never empty.
std::string clean_name(const std::string& in) {
    std::string out;
    for (unsigned char c : in) {
        if (c >= 0x20 && c != 0x7F && out.size() < MAX_NAME) out.push_back(char(c));
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    while (!out.empty() && out.front() == ' ') out.erase(out.begin());
    return out.empty() ? "Player" : out;
}

uint64_t random64() {
    std::random_device rd;
    return uint64_t(rd()) << 32 ^ rd();
}

// "seat.controller" -> seat, controller; false for "-" or anything else.
bool parse_port(const std::string& s, int& seat, int& controller) {
    return std::sscanf(s.c_str(), "%d.%d", &seat, &controller) == 2 && seat >= 0 && seat < MAX_SEATS &&
           controller >= 0 && controller < PORTS;
}

}  // namespace

uint64_t room_key(const std::string& game_id) {
    uint64_t h = 1469598103934665603ull;
    for (char c : "mp-online/" + game_id) {
        h = (h ^ uint8_t(c)) * 1099511628211ull;
    }
    return h;
}

bool lobby_packet(const uint8_t* p, size_t n) {
    return n >= 4 && (p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24) == MAGIC;
}

bool older_lobby_packet(const uint8_t* p, size_t n) { return n > 4 && lobby_packet(p, n) && p[4] < VERSION; }

struct Lobby::State {
    mutable std::mutex m;
    std::thread thread;
    std::atomic<bool> stop{false};
    UdpSocket sock;
    LobbyOptions opt;
    bool host = false;
    Addr host_addr;
    std::vector<uint8_t> my_set;  // encoded

    // The room (the host's, and a guest's copy of it).
    LobbyView v;

    // The host's view of each guest, by seat (0 unused).
    struct Guest {
        bool in = false;
        uint64_t id = 0;
        Addr addr;
        int64_t heard = 0;
        uint32_t clock = 0;       // its last HI's clock, sent back moved on by how long it was held here
        int64_t clock_at = 0;     // when that HI came
        std::string name = "Player";
        uint32_t ping = 0;
        bool ready = false;
        std::vector<uint8_t> set;
        uint32_t set_size = 0;
        uint32_t have = 0;        // bytes of its set, in order
        bool checked = false;
        std::vector<std::string> lines;  // what differs, for it
        int match_seat = -1;      // once started
        int64_t since = 0;        // in the room since
        uint8_t hears = 0;        // the other guests whose LINK it heard in the last second (bits by seat)
    };
    Guest guests[MAX_SEATS];
    uint64_t pair_secret[MAX_SEATS][MAX_SEATS] = {};  // each two guests' LINK secret, new when either takes its seat
    bool go = false;
    int64_t go_at = 0;
    int match_seats = 0;
    std::string match_ports;

    // A new guest's cookie: what the host sends to the address an HI came from, which the guest's next HI says back
    // before it gets a seat. So a seat, and the ROOM sent to it every 100 ms, is only ever an address that answers:
    // an HI from a made-up address (another's, to aim the room's packets at it, or many, to fill the room) gets one
    // COOKIE, smaller than the HI, and nothing more. Kept nowhere: it is a hash of the address with a secret.
    uint64_t cookie_secret[4] = {random64(), random64(), random64(), random64()};
    uint64_t cookie_for(uint64_t id, Addr from) const {
        Writer w;
        for (uint64_t s : cookie_secret) w.u64(s);
        w.u64(id);
        put_addr(w.b, from);
        auto h = sha256(w.b.data(), w.b.size());
        uint64_t c = 0;
        for (int i = 0; i < 8; i++) c |= uint64_t(h[i]) << (8 * i);
        return c | 1;  // never 0, a guest's "none yet"
    }

    // A guest's own.
    uint64_t my_id = random64();
    uint64_t my_cookie = 0;
    int my_seat = -1;
    // the other guests, as the host's ROOM says them: where to send our LINK, and when theirs last came
    struct Other {
        int seat = 0;
        std::vector<Addr> addrs;  // only those a guest may send to (sendable): with none, the pair is through the host
        uint64_t secret = 0;
        int64_t heard = 0;
        Addr at;                  // where it was heard: the match's link starts there
    };
    std::vector<Other> others;
    int64_t heard = 0, started_ms = 0;
    uint32_t set_have = 0;        // how much of my set the host has
    uint32_t last_ping = 0;
    bool ready = false;

    bool done = false;  // the match was taken
    Lobby::Match match;
    bool match_ready = false;

    void head(Writer& w, uint8_t type) {
        w.u32(MAGIC);
        w.u8(VERSION);
        w.u8(type);
        w.u16(0);
        w.u64(opt.key);
    }

    static void send_via(UdpSocket& via, Addr to, const Writer& w) { via.send_to(to, w.b.data(), w.b.size()); }
    void send(Addr to, const Writer& w) { send_via(sock, to, w); }

    // ---- the host ----

    void host_refresh() {
        v.players.clear();
        LobbyPlayer me;
        me.seat = 0;
        me.name = opt.name;
        me.ready = true;
        me.check = Check::Same;
        me.you = true;
        v.players.push_back(me);
        for (int s = 1; s < MAX_SEATS; s++) {
            Guest& g = guests[s];
            if (!g.in) continue;
            LobbyPlayer p;
            p.seat = s;
            p.name = g.name;
            p.ping_ms = g.ping;
            p.ready = g.ready;
            p.check = !g.checked ? Check::Waiting : g.lines.empty() ? Check::Same : Check::Different;
            v.players.push_back(p);
        }
        // a port whose player left is emptied
        for (auto& port : v.ports) {
            int s = 0, c = 0;
            if (parse_port(port, s, c) && s != 0 && !guests[s].in) port = "-";
        }
        v.not_yet.clear();
        if (v.players.size() < 2) v.not_yet = "Waiting for players to join.";
        for (auto& p : v.players) {
            if (!v.not_yet.empty()) break;
            if (p.check == Check::Waiting) v.not_yet = "Checking " + p.name + "'s game.";
            else if (p.check == Check::Different) v.not_yet = p.name + "'s game differs from yours.";
        }
        if (v.not_yet.empty()) {
            std::vector<std::string> unready;
            for (auto& p : v.players) {
                if (!p.ready) unready.push_back(p.name);
            }
            for (size_t i = 0; i < unready.size(); i++) {
                v.not_yet += (i == 0 ? "" : i + 1 < unready.size() ? ", " : " and ") + unready[i];
            }
            if (!unready.empty()) v.not_yet = "Waiting for " + v.not_yet + " to be ready.";
        }
        for (auto& p : v.players) {
            if (!v.not_yet.empty()) break;
            bool has = false;
            for (auto& port : v.ports) {
                int s = -1, c = 0;
                has = has || (parse_port(port, s, c) && s == p.seat);
            }
            if (!has) v.not_yet = p.name + " has no controller port.";
        }
        v.can_start = v.not_yet.empty();
        // two guests in the room together for 2 s that don't both hear the other's LINK: through the host
        int64_t now = now_ms();
        v.via_host.clear();
        for (int a = 1; a < MAX_SEATS; a++) {
            for (int b = a + 1; b < MAX_SEATS; b++) {
                const Guest &ga = guests[a], &gb = guests[b];
                if (!ga.in || !gb.in || now - std::max(ga.since, gb.since) < LINK_WAIT_MS) continue;
                if (!(ga.hears >> b & 1) || !(gb.hears >> a & 1)) v.via_host.emplace_back(a, b);
            }
        }
    }

    // The seat a new guest gets (-1: none); it takes the first free port.
    int seat_for(uint64_t id, Addr from) {
        if (go) return -1;
        int count = 1;
        for (int s = 1; s < MAX_SEATS; s++) count += guests[s].in;
        if (count >= opt.max_players) return -1;
        for (int s = 1; s < MAX_SEATS; s++) {
            if (guests[s].in) continue;
            guests[s] = Guest{};
            guests[s].in = true;
            guests[s].id = id;
            guests[s].addr = from;
            guests[s].since = now_ms();
            for (int k = 1; k < MAX_SEATS; k++) pair_secret[s][k] = pair_secret[k][s] = random64();
            for (auto& port : v.ports) {
                if (port == "-") {
                    port = std::to_string(s) + ".0";
                    break;
                }
            }
            return s;
        }
        return -1;
    }

    // To the guest with that id (so a BYE with another id, from whoever can send as the host's address, is dropped).
    void host_bye(UdpSocket& via, Addr to, uint64_t id, const std::string& why) {
        Writer w;
        head(w, BYE);
        w.u64(id);
        w.text(why, 200);
        send_via(via, to, w);
    }

    // A guest with an older game, which would wait and then say that nobody answered: a BYE as its own version has it
    // (the same head and layout since OLDEST_TOLD). No seat is taken and nothing is kept, and it is about its HI's size.
    void host_older(uint8_t version, Reader& r, Addr from) {
        if (version < OLDEST_TOLD || version >= VERSION || r.u8() != HI) return;
        r.u16();
        if (r.u64() != opt.key) return;
        uint64_t id = r.u64();
        if (r.bad) return;
        Writer w;
        head(w, BYE);
        w.b[4] = version;
        w.u64(id);
        w.text("Your game is older than the host's: update it.", 200);
        send(from, w);
    }

    void host_packet(uint8_t type, Reader& r, Addr from, int64_t now) {
        if (type == LINK) return;  // the guests' own, never the host's
        uint64_t id = r.u64();
        if (r.bad) return;
        int s = -1;
        for (int k = 1; k < MAX_SEATS; k++) {
            if (guests[k].in && guests[k].id == id) s = k;
        }
        if (type == BYE) {
            if (s > 0) guests[s].in = false;
            return;
        }
        if (s < 0) {
            if (type != HI) return;
            r.u32();  // the rest of the HI, then the cookie it says back
            r.u32();
            r.text();
            r.u8();
            r.u32();
            uint64_t cookie = r.u64();
            if (r.bad || cookie != cookie_for(id, from)) {
                Writer w;
                head(w, COOKIE);
                w.u64(id);
                w.u64(cookie_for(id, from));
                send(from, w);
                return;
            }
            r.at = 16 + 8;  // the head and the id: the HI again
            s = seat_for(id, from);
            if (s < 0) {
                host_bye(sock, from, id, go ? "The match has already started." : "The room is full.");
                return;
            }
        }
        Guest& g = guests[s];
        g.addr = from;  // its latest packet's address: a router that moves it doesn't lose it
        g.heard = now;
        if (type == HI) {
            uint32_t clock = r.u32();
            uint32_t ping = r.u32();
            std::string name = clean_name(r.text());
            bool ready_ = r.u8() != 0;
            uint32_t set_size = r.u32();
            r.u64();  // the cookie, said already
            uint8_t hears = r.u8();
            if (r.bad) return;
            g.hears = uint8_t(hears & ~(1u << s) & ~1u & ((1u << MAX_SEATS) - 1));
            g.clock = clock;
            g.clock_at = now;
            g.name = name;
            g.ping = ping;
            g.ready = ready_;
            if (set_size != g.set_size && set_size <= MAX_SET) {
                g.set_size = set_size;
                g.set.assign(set_size, 0);
                g.have = 0;
                g.checked = false;
                g.lines.clear();
            }
        } else if (type == SET) {
            uint32_t off = r.u32();
            uint32_t len = r.u16();
            const uint8_t* bytes = r.take(len);
            if (!bytes || off != g.have || uint64_t(off) + len > g.set_size || g.checked) return;
            std::memcpy(g.set.data() + off, bytes, len);
            g.have += len;
            if (g.have == g.set_size) {
                GameSet theirs;
                if (!decode_set(g.set.data(), g.set.size(), theirs)) {
                    g.lines = {"Your game sent a game check this host can't read: another version?"};
                } else {
                    g.lines = set_differences(opt.set, theirs, true, s + 1);
                }
                g.checked = true;
            }
        }
    }

    void host_send_room(int s, UdpSocket& via) {
        Guest& g = guests[s];
        Writer w;
        head(w, ROOM);
        w.u64(g.id);
        // moved on by the time it sat here, which is not the network's: the guest's ping is the round trip alone
        w.u32(g.clock + uint32_t(now_ms() - g.clock_at));
        w.u8(uint8_t(s));
        w.u32(g.have);
        w.u8(uint8_t(v.players.size()));
        for (auto& p : v.players) {
            w.u8(uint8_t(p.seat));
            w.text(p.name, MAX_NAME);
            w.u16(uint16_t(std::min<uint32_t>(p.ping_ms, 65535)));
            w.u8(uint8_t(p.ready));
            w.u8(uint8_t(p.check));
        }
        for (auto& port : v.ports) w.text(port, 8);
        w.u8(uint8_t(v.delay));
        w.u8(uint8_t(v.new_save));
        // the other guests, for its LINKs, and the pairs that go through the host
        uint8_t n = 0;
        for (int k = 1; k < MAX_SEATS; k++) n += k != s && guests[k].in;
        w.u8(n);
        for (int k = 1; k < MAX_SEATS; k++) {
            if (k == s || !guests[k].in) continue;
            w.u8(uint8_t(k));
            std::vector<Addr> at{guests[k].addr};
            if (opt.also_at) {
                for (const Addr& a : opt.also_at(guests[k].addr)) at.push_back(a);
            }
            if (at.size() > MAX_ADDRS) at.resize(MAX_ADDRS);
            w.u8(uint8_t(at.size()));
            for (const Addr& a : at) put_addr(w.b, a);
            w.u64(pair_secret[s][k]);
        }
        w.u8(uint8_t(v.via_host.size()));
        for (auto& pr : v.via_host) {
            w.u8(uint8_t(pr.first));
            w.u8(uint8_t(pr.second));
        }
        // what differs in its game: as many lines as fit
        std::vector<std::string> lines;
        size_t bytes = 0;
        for (auto& l : g.lines) {
            std::string one = l.substr(0, 200);
            if (bytes + one.size() + 1 > MAX_LINES_BYTES) break;
            bytes += one.size() + 1;
            lines.push_back(std::move(one));
        }
        w.u8(uint8_t(lines.size()));
        for (auto& l : lines) w.text(l, 200);
        w.u8(uint8_t(go));
        if (go) {
            w.u8(uint8_t(match_seats));
            w.u8(uint8_t(g.match_seat));
            w.text(match_ports, 64);
        }
        send_via(via, g.addr, w);
    }

    // The match's seats: the host 0, then the guests in seat order; the ports by them.
    void host_go(int64_t now) {
        int map[MAX_SEATS];
        int n = 1;
        map[0] = 0;
        for (int s = 1; s < MAX_SEATS; s++) {
            map[s] = guests[s].in ? n++ : -1;
            guests[s].match_seat = map[s];
        }
        match_seats = n;
        match_ports.clear();
        for (int p = 0; p < PORTS; p++) {
            int s = 0, c = 0;
            std::string one = "-";
            if (parse_port(v.ports[p], s, c) && map[s] >= 0) {
                one = std::to_string(map[s]) + "." + std::to_string(c);
            }
            match_ports += (p ? "," : "") + one;
        }
        go = true;
        go_at = now;
    }

    // ---- a guest ----

    void guest_packet(uint8_t type, Reader& r, int64_t now) {
        // every packet of the host's says the id this copy sent it: one from anyone else is dropped
        if (r.u64() != my_id || r.bad) return;
        if (type == COOKIE) {
            my_cookie = r.u64();
            if (r.bad) my_cookie = 0;
            return;
        }
        if (type == BYE) {
            std::string why = r.text();
            close(why.empty() ? "The host closed the room." : why);
            return;
        }
        if (type != ROOM) return;
        uint32_t clock = r.u32();
        int seat = r.u8();
        uint32_t have = r.u32();
        int count = r.u8();
        std::vector<LobbyPlayer> players;
        for (int i = 0; i < count && !r.bad; i++) {
            LobbyPlayer p;
            p.seat = r.u8();
            p.name = clean_name(r.text());
            p.ping_ms = r.u16();
            p.ready = r.u8() != 0;
            p.check = Check(std::min<uint8_t>(r.u8(), uint8_t(Check::Different)));
            p.you = p.seat == seat;
            players.push_back(p);
        }
        std::string ports[PORTS];
        for (auto& port : ports) port = r.text();
        int delay = r.u8();
        bool new_save = r.u8() != 0;
        int n_others = r.u8();
        std::vector<Other> others_;
        for (int i = 0; i < n_others && i < MAX_SEATS && !r.bad; i++) {
            Other o;
            o.seat = r.u8();
            int n_addrs = r.u8();
            if (n_addrs > int(MAX_ADDRS)) r.bad = true;
            for (int k = 0; k < n_addrs && !r.bad; k++) {
                Addr a = read_addr(r);
                if (sendable(a, host_addr.loopback())) o.addrs.push_back(a);
            }
            o.secret = r.u64();
            // a LINK heard before stays heard while the host still says the same seat, address and secret
            for (auto& old : others) {
                if (old.seat == o.seat && old.secret == o.secret &&
                    std::find(o.addrs.begin(), o.addrs.end(), old.at) != o.addrs.end()) {
                    o.heard = old.heard;
                    o.at = old.at;
                }
            }
            if (o.seat > 0 && o.seat < MAX_SEATS && o.seat != seat) others_.push_back(o);
        }
        if (n_others >= MAX_SEATS) r.bad = true;
        int n_pairs = r.u8();
        std::vector<std::pair<int, int>> via;
        for (int i = 0; i < n_pairs && !r.bad; i++) {
            int a = r.u8(), b = r.u8();
            if (a > 0 && a < b && b < MAX_SEATS) via.emplace_back(a, b);
        }
        if (n_pairs > MAX_SEATS * (MAX_SEATS - 1) / 2) r.bad = true;
        int lines = r.u8();
        std::vector<std::string> diff;
        for (int i = 0; i < lines && !r.bad; i++) diff.push_back(r.text());
        bool started = r.u8() != 0;
        int seats = 0, mseat = -1;
        std::string mports;
        if (started) {
            seats = r.u8();
            mseat = r.u8();
            mports = r.text();
        }
        if (r.bad) return;
        heard = now;
        last_ping = uint32_t(now) - clock;
        if (last_ping > 60000) last_ping = 0;
        my_seat = seat;
        set_have = have;
        v.players = std::move(players);
        for (int p = 0; p < PORTS; p++) v.ports[p] = ports[p];
        v.delay = delay;
        v.new_save = new_save;
        others = std::move(others_);
        v.via_host = std::move(via);
        v.differences = std::move(diff);
        if (v.stage == LobbyStage::Connecting) v.stage = LobbyStage::InRoom;
        if (started && v.stage == LobbyStage::InRoom && mseat > 0 && mseat < seats && seats <= MAX_SEATS) {
            Config c;
            c.role = Role::Join;
            c.host = host_addr;
            c.want_seat = mseat;
            c.seats = seats;
            c.delay = delay;
            c.key = opt.key;
            c.port_map = mports;
            // the match's seats are the room's, packed (host_go): its links start where the LINKs were heard
            for (auto& o : others) {
                int m = 1;
                for (auto& p : v.players) m += p.seat > 0 && p.seat < o.seat;
                if (o.heard && m < MAX_SEATS) c.peer_via[m] = o.at;
            }
            make_match(c, new_save);
        }
    }

    void guest_tick(int64_t now) {
        Writer w;
        head(w, HI);
        w.u64(my_id);
        w.u32(uint32_t(now));
        w.u32(last_ping);
        w.text(opt.name, MAX_NAME);
        w.u8(uint8_t(ready));
        w.u32(uint32_t(my_set.size()));
        w.u64(my_cookie);
        uint8_t hears = 0;
        for (auto& o : others) {
            if (o.heard && now - o.heard < LINK_HEARD_MS) hears |= uint8_t(1u << o.seat);
        }
        w.u8(hears);
        send(host_addr, w);
        // each other guest's LINK: 26 bytes to each address (3 at most) of at most 2 guests, every 100 ms
        if (my_seat > 0) {
            for (auto& o : others) {
                Writer l;
                head(l, LINK);
                l.u64(o.secret);
                l.u8(uint8_t(my_seat));
                l.u8(uint8_t(o.seat));
                for (const Addr& a : o.addrs) send(a, l);
            }
        }
        // the piece of the game set the host lacks next (it takes them only in order), resent until it has it
        if (my_seat > 0 && set_have < my_set.size()) {
            uint32_t len = uint32_t(std::min(SET_PIECE, my_set.size() - set_have));
            Writer p;
            head(p, SET);
            p.u64(my_id);
            p.u32(set_have);
            p.u16(uint16_t(len));
            p.bytes(my_set.data() + set_have, len);
            send(host_addr, p);
        }
    }

    // Another guest's LINK: only from an address the host gave for its seat, with their pair's secret, to my seat.
    void guest_link(Reader& r, Addr from, size_t n, int64_t now) {
        uint64_t secret = r.u64();
        int seat = r.u8(), to = r.u8();
        if (r.bad || n != LINK_SIZE || to != my_seat || my_seat <= 0) return;
        for (auto& o : others) {
            if (o.seat != seat || o.secret != secret) continue;
            if (std::find(o.addrs.begin(), o.addrs.end(), from) == o.addrs.end()) continue;
            // it comes over every way that works: the first stays the link's, while it is heard
            if (o.at != from && o.heard && now - o.heard < LINK_HEARD_MS) continue;
            o.at = from;
            o.heard = now;
        }
    }

    // ---- both ----

    void close(const std::string& why) {
        if (v.stage == LobbyStage::Closed || v.stage == LobbyStage::Started) return;
        v.stage = LobbyStage::Closed;
        v.why = why;
    }

    void make_match(Config c, bool new_save) {
        c.seal = sock.seal_key();   // the match goes on under the room's seal, in a new copy of the program too
        test_settings_from_env(c);  // MPNET_LOG, MPNET_RECORD, ... still come from the environment
        match.config = c;
        match.new_save = new_save;
        v.stage = LobbyStage::Started;
        match_ready = true;
    }

    void run() {
        int64_t last_tick = 0;
        started_ms = now_ms();
        uint8_t buf[MAX_PACKET + 64];
        while (!stop.load()) {
            Addr from;
            int n = sock.recv_from(buf, sizeof buf, from, 10);
            int64_t now = now_ms();
            std::lock_guard<std::mutex> lock(m);
            for (int k = 0; n > 0 && k < 64; k++) {
                Reader r(buf, size_t(n));
                const bool ours = r.u32() == MAGIC;
                const uint8_t version = r.u8();
                if (ours && version == VERSION) {
                    uint8_t type = r.u8();
                    r.u16();
                    if (r.u64() == opt.key && !r.bad) {
                        if (host) {
                            host_packet(type, r, from, now);
                        } else if (from == host_addr || !from.set()) {
                            guest_packet(type, r, now);
                        } else if (type == LINK) {
                            guest_link(r, from, size_t(n), now);
                        }
                    }
                } else if (ours) {
                    if (host) host_older(version, r, from);
                } else if (opt.other) {
                    opt.other(sock, buf, size_t(n), from);
                }
                n = sock.recv_from(buf, sizeof buf, from, 0);
            }
            if (opt.tick) opt.tick(sock);
            if (v.stage == LobbyStage::Closed || match_ready) break;
            if (host) {
                for (int s = 1; s < MAX_SEATS; s++) {
                    if (guests[s].in && now - guests[s].heard > int64_t(opt.give_up_ms)) guests[s].in = false;
                }
                if (!go) host_refresh();
                if (now - last_tick >= TICK_MS) {
                    last_tick = now;
                    for (int s = 1; s < MAX_SEATS; s++) {
                        if (guests[s].in) host_send_room(s, sock);
                    }
                }
                // GO has gone out a few times: the match is the host's to take
                if (go && now - go_at >= 3 * TICK_MS) {
                    Config c;
                    c.role = Role::Host;
                    c.seats = match_seats;
                    c.delay = v.delay;
                    c.key = opt.key;
                    c.port_map = match_ports;
                    for (int s = 1; s < MAX_SEATS; s++) {
                        // the match's seats are the room's guests' addresses: a HELLO from anywhere else gets none
                        int m = guests[s].match_seat;
                        if (guests[s].in && m > 0 && m < MAX_SEATS) c.seat_addr[m] = guests[s].addr;
                    }
                    make_match(c, v.new_save);
                }
            } else {
                int64_t since = heard ? heard : started_ms;
                if (now - since > int64_t(opt.give_up_ms)) {
                    close(heard ? "The host stopped answering."
                                : "No answer from the host. Check the address, and that the host's port is open "
                                  "(forwarded on the router, or opened by UPnP), and that you both have the game's "
                                  "same version.");
                    break;
                }
                if (now - last_tick >= TICK_MS) {
                    last_tick = now;
                    guest_tick(now);
                }
            }
        }
    }

    // After the start, on the match's socket: a guest still sending HI missed GO, so it is told again; everything of
    // the room's is dropped.
    bool drop(UdpSocket& s, const uint8_t* p, size_t n) {
        if (punch_is_probe(p, n)) return true;  // a room code's punch, late
        if (!lobby_packet(p, n)) return false;
        if (!host) return true;
        std::lock_guard<std::mutex> lock(m);
        Reader r(p, n);
        r.u32();
        if (r.u8() != VERSION || r.u8() != HI) return true;
        r.u16();
        if (r.u64() != opt.key) return true;
        uint64_t id = r.u64();
        for (int k = 1; k < MAX_SEATS; k++) {
            // to the guest's last known address: the core's drop doesn't say whose the packet was
            if (!r.bad && guests[k].in && guests[k].id == id) host_send_room(k, s);
        }
        return true;
    }
};

Lobby::Lobby(std::shared_ptr<State> s) : s_(std::move(s)) {}

Lobby::~Lobby() {
    leave();  // says goodbye unless the match started or the room closed
}

std::unique_ptr<Lobby> Lobby::host(UdpSocket socket, LobbyOptions options) {
    auto s = std::make_shared<State>();
    s->sock = std::move(socket);
    s->opt = std::move(options);
    s->opt.name = clean_name(s->opt.name);
    s->opt.max_players = std::clamp(s->opt.max_players, 2, MAX_SEATS);
    s->host = true;
    s->v.host = true;
    s->v.stage = LobbyStage::InRoom;
    s->v.port = s->sock.local_addr().port;
    s->v.ports[0] = "0.0";
    for (int p = 1; p < PORTS; p++) s->v.ports[p] = "-";
    s->host_refresh();
    std::unique_ptr<Lobby> l(new Lobby(s));
    s->thread = std::thread([s] { s->run(); });
    return l;
}

std::unique_ptr<Lobby> Lobby::host(uint16_t port, LobbyOptions options, std::string& why) {
    UdpSocket sock;
    if (!sock.open(port)) {
        why = "Port " + std::to_string(port) + " can't be opened: another program may be using it.";
        return nullptr;
    }
    return host(std::move(sock), std::move(options));
}

std::unique_ptr<Lobby> Lobby::join(UdpSocket socket, Addr host_addr, LobbyOptions options) {
    auto s = std::make_shared<State>();
    s->sock = std::move(socket);
    s->opt = std::move(options);
    s->opt.name = clean_name(s->opt.name);
    s->host_addr = host_addr;
    s->my_set = encode_set(s->opt.set);
    if (s->my_set.size() > MAX_SET) s->my_set.resize(MAX_SET);
    s->v.stage = LobbyStage::Connecting;
    std::unique_ptr<Lobby> l(new Lobby(s));
    s->thread = std::thread([s] { s->run(); });
    return l;
}

std::unique_ptr<Lobby> Lobby::join(Addr host_addr, LobbyOptions options, std::string& why, uint16_t port) {
    UdpSocket sock;
    if (!sock.open(port)) {
        why = "No network socket could be opened.";
        return nullptr;
    }
    return join(std::move(sock), host_addr, std::move(options));
}

LobbyView Lobby::view() const {
    std::lock_guard<std::mutex> lock(s_->m);
    LobbyView v = s_->v;
    if (!s_->host) {
        for (auto& p : v.players) p.you = p.seat == s_->my_seat;
    }
    return v;
}

void Lobby::set_port(int port, const std::string& who) {
    std::lock_guard<std::mutex> lock(s_->m);
    if (!s_->host || s_->go || port < 0 || port >= PORTS) return;
    int s = 0, c = 0;
    if (who == "-") {
        s_->v.ports[port] = "-";
    } else if (parse_port(who, s, c) && (s == 0 || s_->guests[s].in)) {
        s_->v.ports[port] = std::to_string(s) + "." + std::to_string(c);
    }
    s_->host_refresh();
}

void Lobby::set_delay(int frames) {
    std::lock_guard<std::mutex> lock(s_->m);
    if (s_->host && !s_->go) s_->v.delay = std::clamp(frames, 0, 20);
}

void Lobby::set_new_save(bool on) {
    std::lock_guard<std::mutex> lock(s_->m);
    if (s_->host && !s_->go) s_->v.new_save = on;
}

void Lobby::remove(int seat) {
    std::lock_guard<std::mutex> lock(s_->m);
    if (!s_->host || s_->go || seat < 1 || seat >= MAX_SEATS || !s_->guests[seat].in) return;
    s_->host_bye(s_->sock, s_->guests[seat].addr, s_->guests[seat].id, "The host removed you from the room.");
    s_->guests[seat].in = false;
    s_->host_refresh();
}

bool Lobby::start() {
    std::lock_guard<std::mutex> lock(s_->m);
    if (!s_->host || s_->go) return false;
    s_->host_refresh();
    if (!s_->v.can_start) return false;
    s_->host_go(now_ms());
    return true;
}

void Lobby::set_ready(bool ready) {
    std::lock_guard<std::mutex> lock(s_->m);
    s_->ready = ready;
}

void Lobby::leave() {
    {
        std::lock_guard<std::mutex> lock(s_->m);
        if (s_->v.stage != LobbyStage::Closed && !s_->match_ready && s_->sock.is_open()) {
            if (s_->host) {
                for (int s = 1; s < MAX_SEATS; s++) {
                    if (s_->guests[s].in)
                        s_->host_bye(s_->sock, s_->guests[s].addr, s_->guests[s].id, "The host closed the room.");
                }
            } else {
                Writer w;
                s_->head(w, BYE);
                w.u64(s_->my_id);
                s_->send(s_->host_addr, w);
            }
            s_->close("You left the room.");
        }
    }
    s_->stop = true;
    if (s_->thread.joinable()) s_->thread.join();
}

Lobby::Match Lobby::take_match() {
    s_->stop = true;
    if (s_->thread.joinable()) s_->thread.join();
    std::lock_guard<std::mutex> lock(s_->m);
    Match m;
    if (!s_->match_ready || s_->done) return m;
    s_->done = true;
    s_->opt.tick = nullptr;  // a room code's mailbox closes: the room is done with it
    s_->opt.other = nullptr;
    s_->opt.also_at = nullptr;
    m.config = s_->match.config;
    m.new_save = s_->match.new_save;
    m.socket = std::move(s_->sock);
    auto s = s_;
    m.drop = [s](UdpSocket& sock, const uint8_t* p, size_t n) { return s->drop(sock, p, n); };
    return m;
}

}  // namespace netplay
