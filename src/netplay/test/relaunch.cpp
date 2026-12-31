// A match handed to a new copy of the program (relaunch.h), with no network and no second process
// (tools/netplay/test_room_code.py's relaunch check plays one between processes). Checks:
//   text     a host's and a guest's match read back as written; what isn't a match (an unknown word, a bad
//            number, no key, a guest with no host) is refused, saying why
//   take     MPNET_MATCH taken up: the port bound again, the setting removed, a room's and a punch's late packets
//            dropped and nothing else; none set: false with no why; a port another socket holds: refused in time
//
// Exit code 0 when all pass.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "../relaunch.h"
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
              x.seats == y.seats && x.delay == y.delay && x.key == y.key && x.port_map == y.port_map &&
              a.port == b.port && a.ip6 == b.ip6 && a.new_save == b.new_save && a.forwarded == b.forwarded;
    for (int s = 0; s < MAX_SEATS; s++) ok = ok && x.seat_addr[s] == y.seat_addr[s] && x.peer_via[s] == y.peer_via[s];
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

    std::string good = match_text(guest);
    for (const std::string& t : {std::string(""), std::string("mpm2 ") + good.substr(5), good + " colour=red",
                                 good + " seats=9", good + " delay=x", good + " addr9=1.2.3.4:5", good + " ip6=1.2.3.4:5",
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
    h.port = port;
    // the test settings, with no MPNET_HOST, MPNET_JOIN or MPNET_REPLAY beside them
    set_env("MPNET_LOG", "a-folder");
    set_env("MPNET_GIVE_UP", "7");
    set_env("MPNET_MATCH", match_text(h));
    CHECK(take_handed_match(m, why, 2000));
    CHECK(why.empty());
    CHECK(m.socket.is_open() && m.socket.local_addr().port == port);
    CHECK(m.config.role == Role::Host && m.config.key == 42);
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

}  // namespace

int main() {
    std::printf("text\n");
    text();
    std::printf("take\n");
    take();
    std::printf(failures ? "netplay_relaunch: %d failed\n" : "netplay_relaunch: all passed\n", failures);
    return failures ? 1 : 0;
}
