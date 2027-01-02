// The engine's hole punch (src/netplay/punch.h) as a program, for tools/netplay/test_punch.sh: one player of a punch,
// with a file standing in for the room's mailbox. Also checks the STUN and candidate-line code against fixed bytes.
//
//   punch_cli selftest
//   punch_cli run --stun <a.b.c.d:port>[,...] --out <file> --in <file> [--no-probe] [--timeout <ms>] [--messages <n>]
//
// run: gathers (the named STUN servers only), writes this side's line to --out, waits for the other's at --in, punches,
// then sends <n> numbered datagrams over the punched socket and counts the other's. Prints "gather: ...",
// "punch: ok <peer>" or "punch: failed <why>", and "data: sent <n> got <m>"; exits 0 only when the punch worked and
// every datagram came.
//
// Build (a C++17 compiler, from the engine's root):
//   c++ -std=c++17 -O1 -Isrc/netplay src/netplay/udp.cpp src/netplay/stun.cpp src/netplay/punch.cpp
//       tools/netplay/punch_cli.cpp -o punch_cli -pthread (on one line; Windows: add -lws2_32 with MinGW)

#include "punch.h"
#include "stun.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>

using namespace netplay;

static int failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

static Addr addr(const char* text) {
    Addr a;
    CHECK(parse_addr(text, a));
    return a;
}

static Candidates side(uint64_t nonce, std::vector<Addr> addrs) {
    Candidates c;
    c.nonce = nonce;
    c.nat = NatKind::Cone;
    c.addrs = std::move(addrs);
    return c;
}

// Where a peer's probe may come from. The nonces are right each time: every holder of the room code has them.
static void selftest_from() {
    const uint64_t kMine = 1, kTheirs = 2;
    uint8_t ask[22] = {'M', 'P', 'H', 'P', 2, 0, 0, 0, 0, 0, 0, 0, 0, kTheirs, 0, 0, 0, 0, 0, 0, 0, kMine};
    UdpSocket none;  // not open: the answers go nowhere
    auto takes = [&](std::vector<Addr> mine, std::vector<Addr> theirs, const char* from) {
        Punch p(side(kMine, std::move(mine)), side(kTheirs, std::move(theirs)), {});
        return p.take(none, ask, sizeof ask, addr(from));
    };
    const Addr ours = addr("203.0.113.10:4000"), same = addr("203.0.113.10:5000"), other = addr("203.0.113.20:5000");
    const Addr six = addr("[2001:db8::7]:5000");
    CHECK(takes({ours}, {other, six}, "203.0.113.20:5000"));
    CHECK(takes({ours}, {other, six}, "203.0.113.20:9999"));       // its router gave the probe another port
    CHECK(takes({ours}, {other, six}, "[2001:db8::7]:5000"));
    CHECK(!takes({ours}, {other, six}, "[2001:db8::8]:5000"));     // another holder of the code
    CHECK(!takes({ours}, {other, six}, "203.0.113.30:5000"));
    CHECK(!takes({ours}, {other}, "100.64.1.2:5000"));             // two public addresses: no provider's NAT in common
    // One: two homes behind one provider's NAT, unless this PC has 100.64 on another network card (a VPN), which
    // test_punch.sh checks too.
    const bool vpn = local_ip_toward(addr("100.64.1.2:5000")) != local_ip_toward(addr("8.8.8.8:53"));
    CHECK(takes({ours}, {same}, "100.64.1.2:5000") == !vpn);
    if (vpn) printf("selftest: 100.64 is a VPN's here, refused\n");
    CHECK(!takes({ours}, {same}, "10.0.0.9:5000"));                // but only from the provider's range
    CHECK(!takes({ours}, {same}, "100.128.0.1:5000"));
    CHECK(!takes({addr("10.0.0.2:1")}, {addr("10.0.0.2:2")}, "100.64.1.2:5000"));  // a LAN address says nothing
    CHECK(takes({ours}, {other, addr("100.64.1.2:5000")}, "100.64.1.2:7000"));     // named in the line (UPnP told it)
    ask[13]++;
    CHECK(!takes({ours}, {other}, "203.0.113.20:5000"));           // someone else's nonce
}

// Two sides on this machine, each with dead addresses beside a live one: both end on the same live way.
static void selftest_ways() {
    UdpSocket s[2], dead;
    CHECK(s[0].open(0) && s[1].open(0) && dead.open(0));
    Addr one = addr("[::1]:1");
    one.port = 0;
    const bool six = s[0].open6(one) && s[1].open6(one);
    const Addr nobody{0x7f000001, dead.local_addr().port};
    auto four = [&](int i) { return Addr{0x7f000001, s[i].local_addr().port}; };
    for (int way = 0; way < 2; way++) {
        if (way == 1 && !six) {
            printf("selftest: this machine has no ::1, so no punch over it\n");
            break;
        }
        Candidates c[2];
        PunchResult r[2];
        PunchOptions opt;
        opt.timeout_ms = 3000;
        for (int i = 0; i < 2; i++) c[i] = side(100 + i, {nobody, way ? s[i].local_addr6() : four(i)});
        std::thread t([&] { r[1] = punch(s[1], c[1], c[0], opt); });
        r[0] = punch(s[0], c[0], c[1], opt);
        // the second to be done may need an answer from the first, as from the room it goes on to
        std::thread late([&] {
            for (int64_t end = now_ms() + 300; now_ms() < end;) {
                uint8_t buf[64];
                Addr from;
                int n = s[0].recv_from(buf, sizeof buf, from, 20);
                if (n > 0) punch_answer_late(s[0], buf, (size_t)n, from, c[0], c[1]);
            }
        });
        t.join();
        late.join();
        for (int i = 0; i < 2; i++) {
            CHECK(r[i].ok);
            CHECK(r[i].peer == c[1 - i].addrs[1]);
        }
    }
    // nobody there: the sentence names what was tried
    PunchOptions quick;
    quick.timeout_ms = 200;
    PunchResult no = punch(s[0], side(1, {four(0), addr("[2001:db8::1]:1")}), side(2, {nobody}), quick);
    CHECK(!no.ok && no.why.find("Tried: the home network; the other player's PC has no IPv6.") != std::string::npos);
}

static int selftest() {
    // RFC 5769 §2.2, the sample IPv4 response: XOR-MAPPED-ADDRESS 192.0.2.1:32853. Its MESSAGE-INTEGRITY and
    // FINGERPRINT are not checked here (a Binding request carries no credentials), so their bytes are filler.
    const uint8_t txn[12] = {0xb7, 0xe7, 0xa7, 0x01, 0xbc, 0x34, 0xd6, 0x86, 0xfa, 0x87, 0xdf, 0xae};
    uint8_t resp[80] = {
        0x01, 0x01, 0x00, 0x3c, 0x21, 0x12, 0xa4, 0x42, 0xb7, 0xe7, 0xa7, 0x01, 0xbc, 0x34, 0xd6, 0x86,
        0xfa, 0x87, 0xdf, 0xae, 0x80, 0x22, 0x00, 0x0b, 't',  'e',  's',  't',  ' ',  'v',  'e',  'c',
        't',  'o',  'r',  ' ',  0x00, 0x20, 0x00, 0x08, 0x00, 0x01, 0xa1, 0x47, 0xe1, 0x12, 0xa6, 0x43,
        0x00, 0x08, 0x00, 0x14, 1,    2,    3,    4,    5,    6,    7,    8,    9,    10,   11,   12,
        13,   14,   15,   16,   17,   18,   19,   20,   0x80, 0x28, 0x00, 0x04, 0xc0, 0x7d, 0x4c, 0x96,
    };
    Addr mapped;
    CHECK(stun_looks_like(resp, sizeof resp));
    CHECK(stun_parse_binding_response(resp, sizeof resp, txn, mapped));
    CHECK(to_string(mapped) == "192.0.2.1:32853");

    uint8_t other_txn[12];
    memcpy(other_txn, txn, 12);
    other_txn[11] ^= 1;
    CHECK(!stun_parse_binding_response(resp, sizeof resp, other_txn, mapped)); // someone else's answer
    for (size_t cut = 0; cut < sizeof resp; cut++) {                          // every short read refused, none overrun
        Addr m;
        if (cut < sizeof resp) CHECK(!stun_parse_binding_response(resp, cut, txn, m));
    }
    uint8_t lying[80];
    memcpy(lying, resp, sizeof lying);
    lying[39] = 0xff; // XOR-MAPPED-ADDRESS claims 255 bytes, past the message
    CHECK(!stun_parse_binding_response(lying, sizeof lying, txn, mapped));

    // An RFC 3489 server's plain MAPPED-ADDRESS, 10.1.2.3:4000.
    uint8_t old[32] = {0x01, 0x01, 0x00, 0x0c, 0x21, 0x12, 0xa4, 0x42, 0xb7, 0xe7, 0xa7, 0x01, 0xbc, 0x34, 0xd6, 0x86,
                       0xfa, 0x87, 0xdf, 0xae, 0x00, 0x01, 0x00, 0x08, 0x00, 0x01, 0x0f, 0xa0, 10,   1,    2,    3};
    CHECK(stun_parse_binding_response(old, sizeof old, txn, mapped) && to_string(mapped) == "10.1.2.3:4000");

    uint8_t req[kStunHeaderSize];
    stun_binding_request(req, txn);
    const uint8_t want_req[8] = {0x00, 0x01, 0x00, 0x00, 0x21, 0x12, 0xa4, 0x42};
    CHECK(memcmp(req, want_req, 8) == 0 && memcmp(req + 8, txn, 12) == 0);

    Addr a;
    CHECK(parse_addr("203.0.113.7:3478", a) && a.ip == 0xcb007107 && a.port == 3478);
    CHECK(!parse_addr("203.0.113.7", a));
    CHECK(!parse_addr("203.0.113.256:1", a));
    CHECK(!parse_addr("203.0.113.7:0", a));
    CHECK(!parse_addr("203.0.113.7:65536", a));
    CHECK(!parse_addr("1.2.3.4.5:6", a));
    CHECK(!parse_addr("1.2.3.4:5 ", a));
    CHECK(parse_addr("[2001:db8::7]:3478", a) && a.is6() && a.port == 3478 && to_string(a) == "[2001:db8::7]:3478");
    CHECK(!parse_addr("[2001:db8::7]", a) && !parse_addr("2001:db8::7:3478", a) && !parse_addr("[1.2.3.4]:5", a));
    CHECK(!parse_addr("[::ffff:1.2.3.4]:5", a));  // an IPv4 address in IPv6's clothes

    Candidates c;
    c.nonce = 0x0123456789abcdefULL;
    c.nat = NatKind::Cone;
    c.addrs = {Addr{0xcb00710a, 40000}, Addr{0x0a000002, 5000}};
    std::string line = encode(c);  // a guest's: no key
    CHECK(line == "mpp3 0123456789abcdef cone - 203.0.113.10:40000 10.0.0.2:5000");
    Candidates back;
    c.addrs.push_back(addr("[2001:db8::7]:5000"));
    line = encode(c);
    CHECK(line == "mpp3 0123456789abcdef cone - 203.0.113.10:40000 10.0.0.2:5000 [2001:db8::7]:5000");
    CHECK(decode(line, back) && back.nonce == c.nonce && back.nat == c.nat && back.addrs == c.addrs);
    CHECK(back.version == 3 && back.seal == no_seal);
    // the host's, with the room's key
    c.seal.fill(0xa5);
    std::string a5;
    for (int i = 0; i < 32; i++) a5 += "a5";
    line = encode(c);
    CHECK(line == "mpp3 0123456789abcdef cone " + a5 + " 203.0.113.10:40000 10.0.0.2:5000 [2001:db8::7]:5000");
    CHECK(decode(line, back) && back.seal == c.seal && back.addrs == c.addrs);
    CHECK(!decode("mpp3 0123456789abcdef cone " + a5.substr(2) + " 1.2.3.4:5", back));  // not a whole key
    CHECK(!decode("mpp3 0123456789abcdef cone 1.2.3.4:5", back) && !decode("mpp3 0123456789abcdef cone", back));
    CHECK(!decode("mpp3 0123456789abcdef cone " + a5, back));  // no address
    // version 2, a game from before the seal
    CHECK(decode("mpp2 0123456789abcdef cone 1.2.3.4:5 [2001:db8::7]:5", back) && back.version == 2 &&
          back.seal == no_seal && back.addrs.size() == 2);
    // version 1, a game from before IPv6: read, and written without the IPv6 address
    CHECK(decode("mpp1 0123456789abcdef cone 1.2.3.4:5", back) && back.version == 1);
    c.version = 1;
    CHECK(encode(c).find(a5) == std::string::npos);  // and never with the key
    CHECK(encode(c) == "mpp1 0123456789abcdef cone 203.0.113.10:40000 10.0.0.2:5000");
    CHECK(!decode("mpp1 0123456789abcdef cone [2001:db8::7]:5", back));
    CHECK(!decode("mpp4 0123456789abcdef cone - 1.2.3.4:5", back));         // a newer version
    CHECK(line_version("mpp1 x") == 1 && line_version("mpp3 x") == 3 && line_version("mpp12 ") == 12);
    CHECK(line_version("") == 0 && line_version("mpp") == 0 && line_version("mpp2") == 0 && line_version("mpq2 x") == 0);
    CHECK(!decode("mpp1 0123456789abcdef cone", back));                     // no address
    CHECK(!decode("mpp1 0123456789ABCDEF cone 1.2.3.4:5", back));           // upper case is not what encode writes
    CHECK(!decode("mpp1 0123456789abcdef open 1.2.3.4:5", back));           // no such kind
    CHECK(!decode("mpp1 0123456789abcdef cone 1.2.3.4:5 x", back));         // junk
    std::string many = "mpp1 0123456789abcdef cone";
    for (int i = 1; i <= 9; i++) many += " 1.2.3.4:" + std::to_string(i);
    CHECK(!decode(many, back)); // more than kMaxCandidates

    uint8_t probe[22] = {'M', 'P', 'H', 'P', 1};
    CHECK(punch_is_probe(probe, 22) && !punch_is_probe(probe, 21) && !stun_looks_like(probe, 22));

    selftest_from();
    selftest_ways();

    printf("selftest: %s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}

static bool read_line(const std::string& path, std::string& line) {
    std::ifstream f(path);
    return f && std::getline(f, line) && !line.empty();
}

static int run(int argc, char** argv) {
    std::string out, in;
    GatherOptions g;
    PunchOptions p;
    int messages = 100;
    for (int i = 2; i < argc; i++) {
        std::string k = argv[i];
        const char* v = i + 1 < argc ? argv[i + 1] : nullptr;
        if (k == "--no-probe") p.probe = false;
        else if (!v) return fprintf(stderr, "%s needs a value\n", k.c_str()), 2;
        else if (k == "--out") out = argv[++i];
        else if (k == "--in") in = argv[++i];
        else if (k == "--timeout") p.timeout_ms = atoi(argv[++i]);
        else if (k == "--messages") messages = atoi(argv[++i]);
        else if (k == "--stun") {
            std::stringstream ss(argv[++i]);
            std::string one;
            while (std::getline(ss, one, ',')) {
                Addr a;
                if (!parse_addr(one, a)) return fprintf(stderr, "bad --stun %s\n", one.c_str()), 2;
                g.stun_servers.push_back(a);
            }
        } else return fprintf(stderr, "unknown %s\n", k.c_str()), 2;
    }
    if (out.empty() || in.empty() || g.stun_servers.empty()) return fprintf(stderr, "needs --stun, --out, --in\n"), 2;

    UdpSocket sock;
    if (!sock.open(0)) return fprintf(stderr, "no socket\n"), 1;
    Candidates mine = gather(sock, g);
    std::string line = encode(mine);
    printf("gather: %s\n", line.c_str());
    fflush(stdout);
    {
        std::ofstream f(out + ".tmp");
        f << line << "\n";
    }
    std::rename((out + ".tmp").c_str(), out.c_str());

    Candidates theirs;
    std::string their_line;
    for (int waited = 0; !read_line(in, their_line); waited += 20) {
        if (waited > 30000) return printf("punch: failed no line from the other side\n"), 1;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    if (!decode(their_line, theirs)) return printf("punch: failed bad line %s\n", their_line.c_str()), 1;

    PunchResult r = punch(sock, mine, theirs, p);
    if (!r.ok) return printf("punch: failed %s\n", r.why.c_str()), 1;
    printf("punch: ok %s\n", to_string(r.peer).c_str());
    fflush(stdout);

    // Numbered datagrams both ways, the other's probes still answered (the core's job once it has the socket).
    int sent = 0, got = 0;
    std::vector<bool> seen(messages, false);
    int64_t next_send = now_ms(), give_up = now_ms() + 5000;
    while (now_ms() < give_up && (sent < messages || got < messages)) {
        if (sent < messages && now_ms() >= next_send) {
            char msg[32];
            int n = snprintf(msg, sizeof msg, "data %d", sent++);
            sock.send_to(r.peer, msg, (size_t)n);
            next_send = now_ms() + 5;
        }
        uint8_t buf[64];
        Addr from;
        int n = sock.recv_from(buf, sizeof buf - 1, from, 5);
        if (n <= 0 || punch_answer_late(sock, buf, (size_t)n, from, mine, theirs) || from != r.peer) continue;
        buf[n] = 0;
        int k = -1;
        if (sscanf((const char*)buf, "data %d", &k) == 1 && k >= 0 && k < messages && !seen[k]) {
            seen[k] = true;
            got++;
        }
    }
    // Answer a while longer, so a peer still counting gets every probe answered and this side's datagrams in.
    for (int64_t end = now_ms() + 500; now_ms() < end;) {
        uint8_t buf[64];
        Addr from;
        int n = sock.recv_from(buf, sizeof buf, from, 20);
        if (n > 0) punch_answer_late(sock, buf, (size_t)n, from, mine, theirs);
    }
    printf("data: sent %d got %d\n", sent, got);
    return got == messages ? 0 : 1;
}

int main(int argc, char** argv) {
    if (argc >= 2 && strcmp(argv[1], "selftest") == 0) return selftest();
    if (argc >= 2 && strcmp(argv[1], "run") == 0) return run(argc, argv);
    fprintf(stderr, "usage: punch_cli selftest | run --stun <addr>[,...] --out <file> --in <file> [--no-probe] "
                    "[--timeout ms] [--messages n]\n");
    return 2;
}
