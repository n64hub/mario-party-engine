// A match handed to a new copy of the program (relaunch.h), with no network and no second process
// (tools/netplay/test_room_code.py's relaunch check plays one between processes). Checks:
//   text     a host's and a guest's match read back as written; what isn't a match (an unknown word, a bad
//            number, no key, a guest with no host) is refused, saying why
//   take     MPNET_MATCH taken up: the port bound again, the setting removed, a room's and a punch's late packets
//            dropped and nothing else; none set: false with no why; a port another socket holds: refused in time
//   back     a match's file (return_match.h): found while the others wait and taken up as it was, the host's save with
//            it; not one whose port a running copy has, whose time is past, or that can't be read; gone when the match is
//
// Exit code 0 when all pass.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include "../relaunch.h"
#include "../return_match.h"
#include "../udp.h"

using namespace netplay;

namespace {

int failures = 0;

#define CHECK(cond)                                                  \
    do {                                                             \
        if (!(cond)) {                                               \
            std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                              \
        }                                                            \
    } while (0)

void set_env(const char* name, const std::string& value) {
#ifdef _WIN32
    _putenv_s(name, value.c_str());
#else
    setenv(name, value.c_str(), 1);
#endif
}

bool same(const HandedMatch& a, const HandedMatch& b) {
    const Config &x = a.config, &y = b.config;
    bool ok = x.role == y.role && x.port == y.port && x.host == y.host && x.want_seat == y.want_seat &&
              x.seats == y.seats && x.delay == y.delay && x.key == y.key && x.seal == y.seal && x.port_map == y.port_map &&
              a.port == b.port && a.ip6 == b.ip6 && a.new_save == b.new_save && a.forwarded == b.forwarded;
    for (int s = 0; s < MAX_SEATS; s++) ok = ok && x.seat_addr[s] == y.seat_addr[s] && x.peer_via[s] == y.peer_via[s];
    ok = ok && x.again == y.again && x.gen == y.gen && x.returns == y.returns && x.go_on == y.go_on;
    for (int s = 0; s < MAX_SEATS; s++) ok = ok && x.seat_secret[s] == y.seat_secret[s];
    return ok;
}

void text() {
    HandedMatch host;
    host.config.role = Role::Host;
    host.config.seats = 4;
    host.config.delay = 3;
    host.config.key = 0xfedcba9876543210ull;
    host.config.port_map = "0.0,1.0,2.1,-";
    parse_addr("203.0.113.7:50123", host.config.seat_addr[1]);
    parse_addr("198.51.100.2:40000", host.config.seat_addr[2]);
    host.port = host.config.port = 50000;
    host.forwarded = true;
    for (size_t i = 0; i < host.config.seal.size(); i++) host.config.seal[i] = uint8_t(200 + i);
    HandedMatch back;
    std::string why;
    CHECK(parse_match_text(match_text(host), back, why));
    CHECK(same(host, back));

    HandedMatch guest;
    guest.config.role = Role::Join;
    parse_addr("203.0.113.9:50000", guest.config.host);
    guest.config.want_seat = 2;
    guest.config.key = 1;
    guest.config.port_map = "0.0,1.0";
    parse_addr("[2001:db8::7]:41000", guest.config.peer_via[1]);
    parse_addr("[2001:db8::2:1]:61001", guest.ip6);
    guest.port = guest.config.port = 61000;
    guest.new_save = true;
    CHECK(parse_match_text(match_text(guest), back, why));
    CHECK(same(guest, back));

    // a match that starts again: the seats' secrets, a guest's its own
    host.config.again = true;
    host.config.gen = 4000000000u;
    host.config.returns = 2;
    host.config.go_on = true;
    host.config.seat_secret[1] = 0xffffffffffffffffull;
    host.config.seat_secret[2] = 0x12;
    CHECK(parse_match_text(match_text(host), back, why));
    CHECK(same(host, back));
    HandedMatch returns = guest;
    returns.config.again = true;
    returns.config.seat_secret[2] = 0x0123456789abcdefull;
    CHECK(parse_match_text(match_text(returns), back, why));
    CHECK(same(returns, back));
    returns.config.seat_secret[2] = 0;
    CHECK(!parse_match_text(match_text(returns), back, why));

    std::string good = match_text(guest);
    for (const std::string& t : {std::string(""), std::string("mpm2 ") + good.substr(5), good + " colour=red",
                                 good + " seats=9", good + " delay=x", good + " addr9=1.2.3.4:5", good + " ip6=1.2.3.4:5",
                                 good + " again=0", good + " seal=12", good + " seal=" + std::string(64, '0'),
                                 good + " secret4=0000000000000001", good + " secret1=1",
                                 std::string("mpm1 role=host port=5000"), std::string("mpm1 role=join port=5000 key=0000000000000001")}) {
        why.clear();
        CHECK(!parse_match_text(t, back, why));
        CHECK(!why.empty());
    }
}

void take() {
    Lobby::Match m;
    std::string why;
    set_env("MPNET_MATCH", "");
    CHECK(!take_handed_match(m, why, 200));
    CHECK(why.empty());

    UdpSocket probe;
    CHECK(probe.open(0));
    uint16_t port = probe.local_addr().port;
    probe.close();
    HandedMatch h;
    h.config.role = Role::Host;
    h.config.key = 42;
    h.config.seal.fill(9);
    h.port = port;
    // the test settings, with no MPNET_HOST, MPNET_JOIN or MPNET_REPLAY beside them
    set_env("MPNET_LOG", "a-folder");
    set_env("MPNET_GIVE_UP", "7");
    set_env("MPNET_MATCH", match_text(h));
    CHECK(take_handed_match(m, why, 2000));
    CHECK(why.empty());
    CHECK(m.socket.is_open() && m.socket.local_addr().port == port);
    CHECK(m.config.role == Role::Host && m.config.key == 42);
    CHECK(m.config.seal == h.config.seal && m.socket.seal_key() == h.config.seal);  // sealed as the room was
    CHECK(m.config.log_dir == "a-folder" && m.config.give_up_ms == 7000);
    set_env("MPNET_LOG", "");
    set_env("MPNET_GIVE_UP", "");
    const char* left = std::getenv("MPNET_MATCH");
    CHECK(left == nullptr || *left == 0);
    const uint8_t room[24] = {'M', 'P', 'L', 'B', 1};
    const uint8_t game[24] = {'M', 'P', 'N', 'P', 1};
    CHECK(m.drop && m.drop(m.socket, room, sizeof room));
    CHECK(m.drop && !m.drop(m.socket, game, sizeof game));

    // the socket's IPv6 half too, on its own address and port
    Addr one;
    parse_addr("[::1]:1", one);
    one.port = 0;
    UdpSocket both;
    CHECK(both.open(0));
    if (both.open6(one)) {
        HandedMatch six = h;
        six.port = both.local_addr().port;
        six.ip6 = both.local_addr6();
        both.close();
        set_env("MPNET_MATCH", match_text(six));
        Lobby::Match on6;
        CHECK(take_handed_match(on6, why, 2000));
        CHECK(on6.socket.local_addr6() == six.ip6);
    } else {
        std::printf("  this machine has no ::1: the IPv6 half isn't checked\n");
    }

    // the port still held (an old copy that never let go): refused once the wait is over
    set_env("MPNET_MATCH", match_text(h));
    Lobby::Match again;
    CHECK(!take_handed_match(again, why, 300));
    CHECK(why.find("couldn't be opened") != std::string::npos);
}

uint16_t a_free_port() {
    UdpSocket s;
    CHECK(s.open(0));
    return s.local_addr().port;
}

void back() {
    namespace fs = std::filesystem;
    const fs::path dir = fs::current_path() / "relaunch_test_matches";
    fs::remove_all(dir);
    fs::create_directories(dir);
    constexpr uint32_t WAIT = 90000;
    std::string why;
    CHECK(!find_match(dir / "none", WAIT));
    CHECK(!find_match(dir, WAIT));

    HandedMatch h;
    h.config.role = Role::Host;
    h.config.key = 42;
    h.config.again = true;
    h.config.seat_secret[1] = 77;
    h.config.go_on = true;
    h.port = h.config.port = a_free_port();
    std::vector<uint8_t> save(0x20000);
    for (size_t i = 0; i < save.size(); i++) save[i] = uint8_t(i * 7);  // line ends among them
    const fs::path file = dir / ("online_match_" + std::to_string(h.port) + ".match");
    keep_match(dir, h, save);
    CHECK(fs::exists(file));
    {
        UdpSocket playing;  // the match's own copy still runs
        CHECK(playing.open(h.port));
        CHECK(!find_match(dir, WAIT));
        CHECK(fs::exists(file));
    }
    auto r = find_match(dir, WAIT);
    CHECK(r && same(r->match, h) && r->save == save && r->left_ms > 80000 && r->left_ms <= WAIT);
    if (r) {
        Lobby::Match m;
        CHECK(take_match(*r, m, why));
        CHECK(m.socket.is_open() && m.socket.local_addr().port == h.port);
        CHECK(m.config.again && m.config.seat_secret[1] == 77 && m.config.go_on && m.save == save && m.drop);
        CHECK(fs::exists(file));  // until the match is on or given up
    }
    // the match goes on on another port, a guest's with no save: the first file goes
    HandedMatch g = h;
    g.config.role = Role::Join;
    parse_addr("203.0.113.9:50000", g.config.host);
    g.config.want_seat = 1;
    g.port = g.config.port = a_free_port();
    keep_match(dir, g, {});
    CHECK(!fs::exists(file));
    r = find_match(dir, WAIT);
    CHECK(r && same(r->match, g) && r->save.empty());
    const fs::path second = dir / ("online_match_" + std::to_string(g.port) + ".match");
    // closed a while ago, then too long ago
    fs::last_write_time(second, fs::file_time_type::clock::now() - std::chrono::seconds(60));
    r = find_match(dir, WAIT);
    CHECK(r && r->left_ms > 25000 && r->left_ms <= 30000);
    fs::last_write_time(second, fs::file_time_type::clock::now() - std::chrono::seconds(100));
    CHECK(!find_match(dir, WAIT));
    CHECK(!fs::exists(second));
    // over
    keep_match(dir, g, {});
    CHECK(fs::exists(second));
    forget_match();
    CHECK(!fs::exists(second));
    CHECK(!find_match(dir, WAIT));
    // what can't be read, and what isn't a match's
    std::ofstream(dir / "online_match_1.match") << "mpm9 port=1\n";
    std::ofstream(dir / "online.txt") << "name=me\n";
    CHECK(!find_match(dir, WAIT));
    CHECK(!fs::exists(dir / "online_match_1.match") && fs::exists(dir / "online.txt"));
    fs::remove_all(dir);
}

}  // namespace

int main() {
    std::printf("text\n");
    text();
    std::printf("take\n");
    take();
    std::printf("back\n");
    back();
    std::printf(failures ? "netplay_relaunch: %d failed\n" : "netplay_relaunch: all passed\n", failures);
    return failures ? 1 : 0;
}
