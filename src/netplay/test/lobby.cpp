// Online play's room (lobby.h) over UDP on this machine, with no game: a host and guests, each a netplay::Lobby,
// then the match the room starts, each copy a netplay::Session over the room's socket. Checks:
//   room      two guests join: names, seats, ping, ready, the ports; the host can start only once both are ready
//   differs   a guest with another ROM is shown as Different, with the line saying so, and the host can't start
//   match     the started room's copies connect as one match on the host's delay and ports and play frames
//   leave     a guest that leaves is gone from the host's room; the host closing it closes the guests'
//   full      a room of two turns a third player away, saying it is full
//   cookie    an HI gets no seat and no ROOM until it says back the cookie the host sent its address, and the
//             cookie is smaller than the HI (a made-up sender's address gets nothing bigger than what was sent)
//   links     three guests, one behind a forwarder that passes only the host's packets and its own to the host:
//             before the start every copy's room says that one and each of the others can't link straight (their
//             pads will go through the host), and the two others can; a stranger's forged LINKs (every seat, the
//             room's key, guessed secrets) to the guests change nothing
//   ipv6      a guest over IPv6 and one that has none, in one room: they link straight over the first's other address
//             (LobbyOptions::also_at), and the three play a match on the room's sockets
//   older     a guest whose game is older is told to update, in its own version's packet, and gets no seat
//   sealed    a room by code's sockets (udp.h, seal): a guest with the key joins and the match has the key; one without
//             gets no answer, but an older game's guest is still told to update
//   online    online play's switch (netplay::online_menu_on, which menu.cpp's add_option asks before it adds
//             "Online"): on, unless MPNET_ONLINE is 0 (a web page: off, unless it is 1)
//
// Run with no arguments for all of them, or name some. Exit code 0 when all pass.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../lobby.h"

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

GameSet game(uint8_t rom) {
    GameSet set;
    GameItem program;
    program.kind = ItemKind::Program;
    program.version = "1.0.0";
    program.code[0] = 1;
    set.push_back(program);
    GameItem r;
    r.kind = ItemKind::Rom;
    r.code[0] = rom;
    set.push_back(r);
    // a long list of mods, so the set takes several pieces
    for (int i = 0; i < 40; i++) {
        GameItem m;
        m.kind = ItemKind::Mod;
        m.id = "mod_number_" + std::to_string(i);
        m.version = "2.3.4";
        m.name = "A mod with a long display name, number " + std::to_string(i);
        m.code[1] = uint8_t(i);
        set.push_back(m);
    }
    return set;
}

LobbyOptions options(const char* name, uint8_t rom = 7) {
    LobbyOptions o;
    o.name = name;
    o.set = game(rom);
    o.key = 0x1234;
    o.give_up_ms = 3000;
    return o;
}

// Waits up to ms for cond.
bool wait_for(const std::function<bool()>& cond, int ms = 5000) {
    for (int t = 0; t < ms; t += 10) {
        if (cond()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return cond();
}

Addr local(uint16_t port) {
    Addr a;
    parse_addr("127.0.0.1:" + std::to_string(port), a);
    return a;
}

const LobbyPlayer* player(const LobbyView& v, const std::string& name) {
    for (auto& p : v.players)
        if (p.name == name) return &p;
    return nullptr;
}

std::unique_ptr<Lobby> open_host(LobbyOptions o) {
    std::string why;
    auto h = Lobby::host(0, std::move(o), why);
    CHECK(h != nullptr, "%s", why.c_str());
    return h;
}

std::unique_ptr<Lobby> open_guest(const Lobby& host, LobbyOptions o) {
    std::string why;
    auto g = Lobby::join(local(host.view().port), std::move(o), why);
    CHECK(g != nullptr, "%s", why.c_str());
    return g;
}

void test_room() {
    auto host = open_host(options("Host"));
    auto a = open_guest(*host, options("Ann"));
    auto b = open_guest(*host, options("  Bob\x01  "));
    bool in = wait_for([&] {
        auto v = host->view();
        return v.players.size() == 3 && v.players[1].check == Check::Same && v.players[2].check == Check::Same;
    });
    CHECK(in, "both guests in the room, their games checked");
    auto v = host->view();
    CHECK(player(v, "Ann") && player(v, "Bob"), "names, cleaned: %s, %s", v.players[1].name.c_str(),
          v.players[2].name.c_str());
    CHECK(v.ports[0] == "0.0" && v.ports[1] == "1.0" && v.ports[2] == "2.0" && v.ports[3] == "-",
          "each player on the next free port: %s %s %s %s", v.ports[0].c_str(), v.ports[1].c_str(), v.ports[2].c_str(),
          v.ports[3].c_str());
    CHECK(!v.can_start && !host->start(), "not ready: %s", v.not_yet.c_str());
    a->set_ready(true);
    b->set_ready(true);
    CHECK(wait_for([&] { return host->view().can_start; }), "both ready: %s", host->view().not_yet.c_str());
    // the guests see the room
    CHECK(wait_for([&] {
        auto g = a->view();
        const LobbyPlayer* me = player(g, "Ann");
        return g.stage == LobbyStage::InRoom && g.players.size() == 3 && me && me->you && me->ready;
    }),
          "Ann sees the room, herself ready");
    // ping is measured, as the round trip alone: on this machine a few ms, not the host's 100 ms between its sends
    std::this_thread::sleep_for(std::chrono::milliseconds(800));
    CHECK(wait_for([&] {
        auto h = host->view();
        return h.players.size() == 3;
    }),
          "room still whole");
    for (auto& p : host->view().players) {
        CHECK(p.ping_ms < 30, "%s's ping on this machine is %u ms", p.name.c_str(), p.ping_ms);
    }
    host->set_port(3, "2.1");
    host->set_port(1, "-");
    CHECK(!host->view().can_start, "Ann has no port: %s", host->view().not_yet.c_str());
    host->set_port(1, "1.0");
    host->set_delay(4);
    CHECK(wait_for([&] { return b->view().ports[3] == "2.1" && b->view().delay == 4; }), "Bob sees the host's choices");
    host->leave();
    CHECK(wait_for([&] { return a->view().stage == LobbyStage::Closed && b->view().stage == LobbyStage::Closed; }),
          "closing the room closes the guests'");
    CHECK(a->view().why == "The host closed the room.", "why: %s", a->view().why.c_str());
}

void test_differs() {
    auto host = open_host(options("Host"));
    auto a = open_guest(*host, options("Ann", 9));
    a->set_ready(true);
    CHECK(wait_for([&] {
        auto v = host->view();
        return v.players.size() == 2 && v.players[1].check == Check::Different;
    }),
          "Ann's game is Different");
    CHECK(!host->start(), "the host can't start: %s", host->view().not_yet.c_str());
    CHECK(wait_for([&] { return !a->view().differences.empty(); }), "Ann is told what differs");
    auto d = a->view().differences;
    CHECK(!d.empty() && d[0].find("ROM") != std::string::npos, "the line: %s", d.empty() ? "" : d[0].c_str());
}

// A launcher's room (mp_netplay::identity_before_start): the ROM isn't loaded yet, so no set has one.
void test_no_rom_yet() {
    auto before_start = [](const char* name) {
        LobbyOptions o = options(name);
        o.set.erase(std::remove_if(o.set.begin(), o.set.end(), [](const GameItem& i) { return i.kind == ItemKind::Rom; }),
                    o.set.end());
        return o;
    };
    auto host = open_host(before_start("Host"));
    auto a = open_guest(*host, before_start("Ann"));
    a->set_ready(true);
    CHECK(wait_for([&] { return host->view().can_start; }), "no ROM in either set is no difference: %s",
          host->view().not_yet.c_str());
    // a set with a ROM and one without differ, either way round
    GameSet with = game(7), without = before_start("").set;
    CHECK(set_differences(with, without, true, 2).size() == 1, "the guest's ROM is missing");
    CHECK(set_differences(without, with, true, 2).size() == 1, "the host's ROM is missing");
}

void test_match() {
    auto host = open_host(options("Host"));
    auto a = open_guest(*host, options("Ann"));
    a->set_ready(true);
    CHECK(wait_for([&] { return host->view().can_start; }), "ready: %s", host->view().not_yet.c_str());
    host->set_delay(3);
    host->set_new_save(true);
    CHECK(host->start(), "started");
    CHECK(wait_for([&] {
        return host->view().stage == LobbyStage::Started && a->view().stage == LobbyStage::Started;
    }),
          "both Started");
    Lobby::Match hm = host->take_match(), gm = a->take_match();
    CHECK(hm.config.role == Role::Host && hm.config.seats == 2 && hm.config.delay == 3 && hm.new_save,
          "the host's match: seats %d delay %d", hm.config.seats, hm.config.delay);
    CHECK(gm.config.role == Role::Join && gm.config.want_seat == 1 && gm.config.port_map == "0.0,1.0,-,-",
          "the guest's: seat %d ports %s", gm.config.want_seat, gm.config.port_map.c_str());
    // the match's seat 1 is the guest's address alone, and the room had no seat 2
    CHECK(hm.config.seat_addr[1].ip && hm.config.seat_addr[1].port == gm.socket.local_addr().port &&
              !hm.config.seat_addr[2].ip,
          "the host's match takes seat 1 from %s (the guest is on port %u)", to_string(hm.config.seat_addr[1]).c_str(),
          gm.socket.local_addr().port);
    // the match on the room's sockets
    std::vector<uint8_t> rdram[2] = {std::vector<uint8_t>(1 << 20), std::vector<uint8_t>(1 << 20)};
    bool ok[2] = {};
    int frames[2] = {};
    std::vector<uint8_t> snap[2];
    std::atomic<int> playing{2};  // copies whose own frames aren't over
    auto play = [&](int i, Lobby::Match m) {
        Game g;
        g.id = "lobbytest";
        g.rdram_size = 1 << 20;
        g.identity = [] { return game(7); };
        Session s(g, m.config);
        s.use_socket(std::move(m.socket), m.drop);
        ok[i] = s.connect();
        if (!ok[i]) {
            std::printf("  seat %d: %s\n", i, s.error().c_str());
            playing--;
            return;
        }
        Inputs local, agreed;
        for (int f = 0; f < 120; f++) {
            local.pads[0][0] = uint32_t(f * (i + 1));
            if (s.frame(rdram[i].data(), local, agreed) != Result::Playing) break;
            rdram[i][0x1000 + f] = uint8_t(agreed.pads[0][0] + agreed.pads[1][0]);
            frames[i]++;
        }
        snap[i] = rdram[i];
        // a copy that stops first must not end the other's last frames: play on until it has them
        playing--;
        while (playing > 0 && s.frame(rdram[i].data(), Inputs{}, agreed) == Result::Playing) {
        }
        s.leave();
    };
    std::thread t0(play, 0, std::move(hm)), t1(play, 1, std::move(gm));
    t0.join();
    t1.join();
    CHECK(ok[0] && ok[1], "both connected");
    CHECK(frames[0] == 120 && frames[1] == 120, "frames %d %d", frames[0], frames[1]);
    CHECK(snap[0] == snap[1], "the same game on both");
}

void test_leave() {
    auto host = open_host(options("Host"));
    auto a = open_guest(*host, options("Ann"));
    CHECK(wait_for([&] { return host->view().players.size() == 2; }), "Ann in");
    a->leave();
    CHECK(wait_for([&] { return host->view().players.size() == 1; }), "Ann gone");
    CHECK(host->view().ports[1] == "-", "her port emptied: %s", host->view().ports[1].c_str());
    auto b = open_guest(*host, options("Bob"));
    CHECK(wait_for([&] { return host->view().players.size() == 2; }), "Bob in");
    host->remove(1);
    CHECK(wait_for([&] { return b->view().stage == LobbyStage::Closed; }), "Bob removed");
    CHECK(b->view().why == "The host removed you from the room.", "why: %s", b->view().why.c_str());
    // nobody there
    std::string why;
    LobbyOptions o = options("Cat");
    o.give_up_ms = 500;
    auto c = Lobby::join(local(1), o, why);
    CHECK(wait_for([&] { return c->view().stage == LobbyStage::Closed; }), "no host: closed");
    CHECK(c->view().why.find("No answer from the host.") == 0, "why: %s", c->view().why.c_str());
}

void test_full() {
    LobbyOptions o = options("Host");
    o.max_players = 2;
    auto host = open_host(o);
    auto a = open_guest(*host, options("Ann"));
    CHECK(wait_for([&] { return host->view().players.size() == 2; }), "Ann in");
    auto b = open_guest(*host, options("Bob"));
    CHECK(wait_for([&] { return b->view().stage == LobbyStage::Closed; }), "Bob turned away");
    CHECK(b->view().why == "The room is full.", "why: %s", b->view().why.c_str());
}

// A room packet by hand: lobby.cpp's head (u32 'MPLB', u8 version, u8 type, u16 0, u64 key), then the rest.
struct Packet {
    std::vector<uint8_t> b;
    Packet& u8(uint8_t v) { b.push_back(v); return *this; }
    Packet& u16(uint16_t v) { return u8(uint8_t(v)).u8(uint8_t(v >> 8)); }
    Packet& u32(uint32_t v) { return u16(uint16_t(v)).u16(uint16_t(v >> 16)); }
    Packet& u64(uint64_t v) { return u32(uint32_t(v)).u32(uint32_t(v >> 32)); }
    Packet(uint8_t type, uint64_t key, uint8_t version = 4) { u32(0x424C504Du).u8(version).u8(type).u16(0).u64(key); }
};
uint64_t get64(const uint8_t* p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; i++) v |= uint64_t(p[i]) << (8 * i);
    return v;
}

void test_cookie() {
    auto host = open_host(options("Host"));
    UdpSocket s;
    CHECK(s.open(0), "a socket");
    const uint64_t id = 0x5EED5EED12345678ull;
    auto hi = [&](uint64_t cookie) {
        Packet p(1, 0x1234);  // HI
        p.u64(id).u32(0).u32(0).u8(3).u8('E').u8('v').u8('e').u8(0).u32(0).u64(cookie).u8(0);
        return p.b;
    };
    std::vector<uint8_t> first = hi(0);
    uint64_t cookie = 0;
    int cookies = 0, others = 0;
    size_t biggest = 0;
    for (int i = 0; i < 10; i++) {
        s.send_to(local(host->view().port), first.data(), first.size());
        uint8_t buf[1500];
        Addr from;
        int64_t until = now_ms() + 100;
        for (int n; (n = s.recv_from(buf, sizeof buf, from, int(std::max<int64_t>(0, until - now_ms())))) > 0;) {
            if (n >= 32 && buf[5] == 5 && get64(buf + 16) == id) {
                cookies++;
                cookie = get64(buf + 24);
                biggest = std::max(biggest, size_t(n));
            } else {
                others++;
            }
        }
    }
    CHECK(cookies >= 5 && others == 0, "%d cookies, %d other packets for 10 HIs with none", cookies, others);
    CHECK(biggest < first.size(), "a %zu-byte COOKIE for a %zu-byte HI", biggest, first.size());
    CHECK(host->view().players.size() == 1, "%zu players before the cookie came back", host->view().players.size());
    std::vector<uint8_t> second = hi(cookie);
    int rooms = 0;
    for (int i = 0; i < 10 && !rooms; i++) {
        s.send_to(local(host->view().port), second.data(), second.size());
        uint8_t buf[1500];
        Addr from;
        int n = s.recv_from(buf, sizeof buf, from, 100);
        rooms += n >= 24 && buf[5] == 3 && get64(buf + 16) == id;  // ROOM, with the id back
    }
    CHECK(rooms > 0, "no ROOM once the cookie came back");
    CHECK(wait_for([&] { return player(host->view(), "Eve") != nullptr; }), "Eve has a seat with the cookie");
}

void test_links() {
    auto host = open_host(options("Host"));
    // Cat's way to the host: what comes from Cat goes to the host, what comes from the host goes to Cat, nothing else
    UdpSocket fw, cs;
    CHECK(fw.open(0) && cs.open(0), "the forwarder's and Cat's sockets");
    const Addr host_at = local(host->view().port), cat_at = local(cs.local_addr().port);
    std::atomic<bool> over{false};
    std::thread forward([&] {
        uint8_t buf[1500];
        while (!over) {
            Addr from;
            int n = fw.recv_from(buf, sizeof buf, from, 10);
            if (n <= 0) continue;
            if (from == host_at) {
                fw.send_to(cat_at, buf, size_t(n));
            } else if (from == cat_at) {
                fw.send_to(host_at, buf, size_t(n));
            }
        }
    });
    // a stranger sends LINKs to every guest, as every seat, with the room's key and guessed secrets
    std::vector<uint16_t> targets;
    std::mutex tm;
    std::thread eve([&] {
        UdpSocket e;
        e.open(0);
        uint64_t guess = 0;
        while (!over) {
            std::vector<uint16_t> to;
            {
                std::lock_guard<std::mutex> lock(tm);
                to = targets;
            }
            for (uint16_t port : to) {
                for (uint8_t from = 0; from < 5; from++) {
                    for (uint8_t seat = 0; seat < 5; seat++) {
                        Packet p(6, 0x1234);
                        p.u64(guess++ % 3 ? guess * 0x9E3779B97F4A7C15ull : 0).u8(from).u8(seat);
                        e.send_to(local(port), p.b.data(), p.b.size());
                    }
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    });
    std::string why;
    auto a = Lobby::join(local(host->view().port), options("Ann"), why);
    CHECK(wait_for([&] { return host->view().players.size() == 2; }), "Ann in");
    auto b = Lobby::join(local(host->view().port), options("Bob"), why);
    CHECK(wait_for([&] { return host->view().players.size() == 3; }), "Bob in");
    {
        std::lock_guard<std::mutex> lock(tm);
        // Ann's and Bob's ports are unknown to the test: the stranger aims at Cat's, and at the ports either side
        targets = {cs.local_addr().port};
        for (int d = -3; d <= 3; d++) {
            uint16_t port = uint16_t(cat_at.port + d);
            if (d && port != host_at.port && port != fw.local_addr().port) targets.push_back(port);
        }
    }
    auto c = Lobby::join(std::move(cs), local(fw.local_addr().port), options("Cat"));
    CHECK(wait_for([&] { return host->view().players.size() == 4; }), "Cat in");
    auto seat = [&](const char* name) {
        auto v = host->view();  // p points into it
        const LobbyPlayer* p = player(v, name);
        return p ? p->seat : -1;
    };
    int sa = seat("Ann"), sb = seat("Bob"), sc = seat("Cat");
    std::vector<std::pair<int, int>> want = {{std::min(sa, sc), std::max(sa, sc)}, {std::min(sb, sc), std::max(sb, sc)}};
    std::sort(want.begin(), want.end());
    auto says = [&](const Lobby& l) {
        auto v = l.view().via_host;
        std::sort(v.begin(), v.end());
        return v == want;
    };
    CHECK(wait_for([&] { return says(*host) && says(*a) && says(*b) && says(*c); }, 6000),
          "every room says Cat links to neither Ann nor Bob (host: %zu pairs, Ann: %zu)", host->view().via_host.size(),
          a->view().via_host.size());
    // and stays so while the stranger keeps on: Ann and Bob stay linked
    std::this_thread::sleep_for(std::chrono::milliseconds(1500));
    CHECK(says(*host) && says(*a), "still: host %zu pairs, Ann %zu", host->view().via_host.size(),
          a->view().via_host.size());
    over = true;
    forward.join();
    eve.join();
}

void test_ipv6() {
    Addr one;
    parse_addr("[::1]:1", one);
    one.port = 0;
    UdpSocket hs, as;
    CHECK(hs.open(0) && as.open(0), "the sockets");
    if (!hs.open6(one) || !as.open6(one)) {
        std::printf("  skipped: this machine has no ::1\n");
        return;
    }
    const Addr host4 = local(hs.local_addr().port), host6 = hs.local_addr6();
    const Addr ann4 = local(as.local_addr().port), ann6 = as.local_addr6();
    LobbyOptions o = options("Host");
    o.also_at = [&](Addr guest) { return guest == ann6 ? std::vector<Addr>{ann4} : std::vector<Addr>{}; };
    auto host = Lobby::host(std::move(hs), o);
    auto a = Lobby::join(std::move(as), host6, options("Ann"));
    CHECK(wait_for([&] { return host->view().players.size() == 2; }), "Ann in, over IPv6");
    std::string why;
    auto b = Lobby::join(host4, options("Bob"), why);
    CHECK(wait_for([&] { return host->view().players.size() == 3; }), "Bob in, over IPv4");
    a->set_ready(true);
    b->set_ready(true);
    CHECK(wait_for([&] { return host->view().can_start; }), "ready: %s", host->view().not_yet.c_str());
    std::this_thread::sleep_for(std::chrono::milliseconds(2600));  // past LINK_WAIT_MS
    CHECK(host->view().via_host.empty(), "Ann and Bob link straight");
    CHECK(host->start(), "started");
    CHECK(wait_for([&] {
        return host->view().stage == LobbyStage::Started && a->view().stage == LobbyStage::Started &&
               b->view().stage == LobbyStage::Started;
    }),
          "all Started");
    Lobby::Match m[3] = {host->take_match(), a->take_match(), b->take_match()};
    CHECK(m[0].config.seat_addr[1] == ann6, "seat 1 is Ann's IPv6 address: %s",
          to_string(m[0].config.seat_addr[1]).c_str());
    CHECK(m[2].config.peer_via[1] == ann4, "Bob's link to Ann starts at %s", to_string(m[2].config.peer_via[1]).c_str());
    std::vector<uint8_t> rdram[3];
    int frames[3] = {};
    uint32_t linked[3] = {};
    std::atomic<int> playing{3};
    std::vector<uint8_t> snap[3];
    std::thread t[3];
    for (int i = 0; i < 3; i++) {
        rdram[i].resize(1 << 20);
        t[i] = std::thread([&, i] {
            Game g;
            g.id = "lobbytest";
            g.rdram_size = 1 << 20;
            g.identity = [] { return game(7); };
            Session s(g, m[i].config);
            s.use_socket(std::move(m[i].socket), m[i].drop);
            Inputs mine, agreed;
            const bool ok = s.connect();
            CHECK(ok, "seat %d: %s", i, s.error().c_str());
            for (int f = 0; ok && f < 120; f++) {
                mine.pads[0][0] = uint32_t(f * (i + 1));
                if (s.frame(rdram[i].data(), mine, agreed) != Result::Playing) break;
                rdram[i][0x1000 + f] = uint8_t(agreed.pads[0][0] + agreed.pads[1][0] + agreed.pads[2][0]);
                frames[i]++;
            }
            snap[i] = rdram[i];
            linked[i] = s.stats().linked;
            playing--;
            while (ok && playing > 0 && s.frame(rdram[i].data(), Inputs{}, agreed) == Result::Playing) {
            }
            s.leave();
        });
    }
    for (auto& x : t) x.join();
    CHECK(frames[0] == 120 && frames[1] == 120 && frames[2] == 120, "frames %d %d %d", frames[0], frames[1], frames[2]);
    CHECK(snap[0] == snap[1] && snap[0] == snap[2], "the same game on all three");
    CHECK(linked[1] == 4u && linked[2] == 2u, "linked straight in the match: %X %X", linked[1], linked[2]);
}

void test_older() {
    auto host = open_host(options("Host"));
    UdpSocket s;
    CHECK(s.open(0), "a socket");
    const uint64_t id = 0x01DE501DE5012345ull;
    auto answer = [&](uint8_t version, uint64_t key, std::string& text) {
        Packet p(1, key, version);  // HI
        p.u64(id).u32(0).u32(0).u8(3).u8('O').u8('l').u8('d').u8(0).u32(0).u64(0).u8(0);
        s.send_to(local(host->view().port), p.b.data(), p.b.size());
        uint8_t buf[1500];
        Addr from;
        int n = s.recv_from(buf, sizeof buf, from, 300);
        if (n < 25 || buf[4] != version || buf[5] != 4 || get64(buf + 16) != id) return n;  // no BYE to it
        text.assign((const char*)buf + 25, buf[24]);
        return n;
    };
    for (uint8_t version : {uint8_t(2), uint8_t(3)}) {
        std::string text;
        int n = answer(version, 0x1234, text);
        CHECK(text == "Your game is older than the host's: update it.", "version %d: %d bytes, \"%s\"", version, n,
              text.c_str());
    }
    std::string text;
    CHECK(answer(1, 0x1234, text) <= 0 && answer(5, 0x1234, text) <= 0, "a version with no such BYE gets nothing");
    CHECK(answer(3, 0x4321, text) <= 0, "another room's key gets nothing");
    CHECK(host->view().players.size() == 1, "no seat");
}

void test_sealed() {
    SealKey key;
    key.fill(7);
    UdpSocket hs, gs, s;
    CHECK(hs.open(0) && gs.open(0) && s.open(0), "sockets");
    const Addr at = local(hs.local_addr().port);
    hs.seal(key, older_lobby_packet);
    gs.seal(key, nullptr);
    auto host = Lobby::host(std::move(hs), options("Host"));
    auto hi = [&](uint8_t version) {
        Packet p(1, 0x1234, version);
        p.u64(1).u32(0).u32(0).u8(3).u8('O').u8('l').u8('d').u8(0).u32(0).u64(0).u8(0);
        s.send_to(at, p.b.data(), p.b.size());
        uint8_t buf[1500];
        Addr from;
        int n = s.recv_from(buf, sizeof buf, from, 300);
        return n < 25 ? std::string() : std::string((const char*)buf + 25, buf[24]);
    };
    CHECK(hi(4).empty(), "an answer to a guest without the key");
    CHECK(hi(3) == "Your game is older than the host's: update it.", "an older guest isn't told");
    auto guest = Lobby::join(std::move(gs), at, options("Ann"));
    CHECK(wait_for([&] { return host->view().players.size() == 2; }), "Ann in");
    guest->set_ready(true);
    CHECK(wait_for([&] { return host->view().can_start; }), "can start");
    host->start();
    CHECK(wait_for([&] {
              return host->view().stage == LobbyStage::Started && guest->view().stage == LobbyStage::Started;
          }), "started");
    for (Lobby* l : {host.get(), guest.get()}) {
        Lobby::Match m = l->take_match();
        CHECK(m.config.seal == key && m.socket.seal_key() == key, "the match has the room's key");
    }
}

// value null: unset.
void set_env(const char* name, const char* value) {
#ifdef _WIN32
    _putenv_s(name, value ? value : "");  // "" removes it on Windows
#else
    if (value) {
        setenv(name, value, 1);
    } else {
        unsetenv(name);
    }
#endif
}

void test_online() {
    const char* was = std::getenv("MPNET_ONLINE");
    std::string saved = was ? was : "";
    set_env("MPNET_ONLINE", nullptr);
    CHECK(online_menu_on(), "unset: Online");
    for (const char* on : {"1", "", "yes", "10"}) {
        set_env("MPNET_ONLINE", on);
        CHECK(online_menu_on(), "MPNET_ONLINE=%s: Online", on);
    }
    set_env("MPNET_ONLINE", "0");
    CHECK(!online_menu_on(), "MPNET_ONLINE=0: no Online");
    set_env("MPNET_ONLINE", was ? saved.c_str() : nullptr);
}

}  // namespace

int main(int argc, char** argv) {
    struct Test {
        const char* name;
        void (*run)();
    } tests[] = {{"room", test_room}, {"differs", test_differs}, {"norom", test_no_rom_yet}, {"match", test_match},
                 {"leave", test_leave}, {"full", test_full}, {"cookie", test_cookie}, {"links", test_links},
                 {"ipv6", test_ipv6}, {"older", test_older},
                 {"sealed", test_sealed}, {"online", test_online}};
    for (auto& t : tests) {
        bool want = argc < 2;
        for (int i = 1; i < argc; i++) want = want || std::strcmp(argv[i], t.name) == 0;
        if (!want) continue;
        int before = failures;
        std::printf("%s\n", t.name);
        t.run();
        std::printf("  %s\n", failures == before ? "ok" : "FAILED");
    }
    std::printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
