// The hole punch: two players behind home routers reach each other without either forwarding a port. Written from scratch
// for the engine's netplay from the standard technique (RFC 5389's STUN for the public address, RFC 8445's connectivity
// checks for the punch), never from another project's code; docs/netplay.md, Joining without port forwarding.
//
// 1. gather(): each side opens one UDP socket and asks STUN servers which public address and port it leaves its router
//    from. Asking two servers tells whether the router keeps one port for every destination (most do: the punch works)
//    or gives each destination its own (a symmetric NAT: the punch cannot guess the port). Three more ways in go in
//    with it: its LAN address, for two players behind the same router; its router's own address when that is one an
//    internet provider shares out (100.64.0.0/10, and UPnP tells it), for two homes behind the same provider's NAT;
//    and its IPv6 address, which no router changes.
// 2. The two exchange what gather() found, encode()d as one line, through the room's mailbox (encrypted; that part is
//    the mailbox's, not this file's). The line carries a random nonce of each side's, which is what makes a probe theirs.
// 3. punch(): both send probes to every address of the other's, every interval_ms, at once. A side's own probe out
//    through its router opens it for answers from that address; once both have sent, a probe gets through each way.
//    An ASK is answered to where it came from, so an answer from the address asked is a way that works in both
//    directions. The side with the higher nonce TAKEs the first such way and the other says TAKEN: both then have the
//    other's address on it. The socket (not connect()ed: a guest's also hears the other guests of a 3-4 player match)
//    is the UDP link the netplay core runs on.
//
// A probe is 22 bytes starting "MPHP". One side is done a little before the other: datagrams it gets from then on go
// to punch_answer_late() first, which answers a probe and says to drop it. (Lingering in punch() instead would eat the
// core's first packets from a peer done sooner.)

#pragma once

#include "udp.h"

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace netplay {

// How the side's router maps its socket, as two STUN servers saw it.
enum class NatKind : uint8_t {
    Unknown,   // one STUN server answered: no second view to compare
    None,      // the public address is the socket's own: no router in the way
    Cone,      // the same public port to every server: punchable
    Symmetric, // a different public port per server: a probe's port cannot be known ahead
    NoStun,    // no STUN server answered (offline, or UDP blocked): LAN addresses only
};
const char* to_string(NatKind k);

// What one side gives the other through the mailbox.
struct Candidates {
    int version = 3;         // of the line: 1 is a game from before IPv6, 2 one before the seal; both told to update
    uint64_t nonce = 0;
    NatKind nat = NatKind::Unknown;
    SealKey seal = no_seal;  // the host's: the key its room's packets and its match's are sealed under (udp.h)
    std::vector<Addr> addrs; // at most kMaxCandidates
};
constexpr size_t kMaxCandidates = 8;

// One line, "mpp3 <nonce, 16 hex> <nat> <the seal's key, 64 hex, or -> <address:port>...", an IPv6 address in brackets,
// and back. A version 2 line ("mpp2") has no key, a version 1 line IPv4 addresses alone too. decode() refuses anything
// else. The line holds the room's key, so it is for the mailbox's sealed notes alone.
std::string encode(const Candidates& c);
bool decode(std::string_view line, Candidates& out);
// The version a line says it is, readable or not (0: no line at all).
int line_version(std::string_view line);

// The STUN servers gather() asks when the caller names none, in order; docs/netplay.md names them.
extern const char* const kDefaultStunServers[];

struct GatherOptions {
    std::vector<Addr> stun_servers; // empty: kDefaultStunServers, looked up
    int per_server_ms = 1500;
    bool ipv6 = true;
    Addr ip6;                               // this PC's IPv6 address (port 0); none: the one it reaches the internet from
    std::function<uint32_t()> router_ip;    // asks the router its internet address (upnp.h), while STUN is asked
};

// Asks the STUN servers from `sock` (open, carrying nothing else yet) until two have answered, and makes this side's
// Candidates with a fresh nonce. Opens the socket's IPv6 half where the PC has IPv6. No server is asked over IPv6: no
// router changes that address, so the PC knows it.
Candidates gather(UdpSocket& sock, const GatherOptions& opt = {});

struct PunchOptions {
    int timeout_ms = 10000; // give up after this long without both ways working
    int interval_ms = 50;   // between rounds of probes (RFC 8445's Ta)
    bool probe = true;      // false: only answer what comes in (the router test's check that nothing gets in unasked)
};

struct PunchResult {
    bool ok = false;
    Addr peer;       // where the peer is: send to it on `sock` when ok
    std::string why; // when not ok: for the lobby, with the ways tried, and to join by address:port instead
};

PunchResult punch(UdpSocket& sock, const Candidates& mine, const Candidates& theirs, const PunchOptions& opt = {});

// Whether a datagram is one of punch()'s probes.
bool punch_is_probe(const uint8_t* p, size_t n);

// For each datagram the punched socket gets after punch(): true when it is a probe, which the caller drops. One from the
// peer (its nonces, from an address it may come from) is answered, so a peer still punching is done too.
bool punch_answer_late(UdpSocket& sock, const uint8_t* p, size_t n, Addr from, const Candidates& mine,
                       const Candidates& theirs);

// One side of one punch, without a socket of its own or a wait: punch() and PunchHost run it.
class Punch {
public:
    Punch(const Candidates& mine, const Candidates& theirs, const PunchOptions& opt);
    // Sends the probes that are due.
    void tick(UdpSocket& sock, int64_t now);
    // True when the datagram is a probe of this peer's; answered.
    bool take(UdpSocket& sock, const uint8_t* p, size_t n, Addr from);
    bool done() const { return done_; }
    Addr peer() const { return peer_; }  // when done
    // The addresses proven to work in both directions so far.
    std::vector<Addr> working() const;

private:
    struct Way {
        Addr addr;
        bool works = false;
    };
    static constexpr size_t kMaxWays = 16;  // the line's, and those its probes came from
    void send(UdpSocket& sock, uint8_t type, size_t way, Addr to) const;
    void heard_from(Addr from);
    Candidates mine_, theirs_;
    PunchOptions opt_;
    std::vector<Way> ways_;
    int64_t next_ = 0;
    size_t chosen_ = kMaxWays;  // the way this side takes, when it is the one to choose
    bool done_ = false;
    Addr peer_;
    bool heard_old_ = false;    // a version 1 peer's probe came, from peer_
};

// The host of a room punching to its guests from the room's one socket while the room reads it (lobby.h: every guest
// talks to the host's socket). Its public port is the same toward each guest whenever a punch can work at all (a cone
// NAT), so the one line it gathered serves them all, and each guest still has a punch, and a socket, of its own.
// add() a guest's line as it comes through the mailbox (punched once, and only from its own addresses); the room calls tick() on each pass and hands take() each
// datagram that is not its own. The guest runs punch() as ever and is done when this side says it heard it.
class PunchHost {
public:
    explicit PunchHost(Candidates mine, PunchOptions opt = {});
    const Candidates& mine() const { return mine_; }
    void add(const Candidates& theirs);
    // Sends the probes that are due (any thread).
    void tick(UdpSocket& sock);
    // True when the datagram is a probe, which the caller drops; a guest's is answered, to where it came from.
    bool take(UdpSocket& sock, const uint8_t* p, size_t n, Addr from);
    // The other addresses the guest at `at` was proven to be at too (the ways not taken are asked for as long as a punch
    // may last): another guest may reach it on one of those alone, as one with no IPv6 does (lobby.h).
    std::vector<Addr> also_at(Addr at);

private:
    struct Peer {
        int64_t until = 0;
        Punch punch;
    };
    static constexpr size_t kMaxPeers = 16, kMaxSeen = 256;
    Candidates mine_;
    PunchOptions opt_;
    std::mutex m_;
    std::vector<Peer> peers_;
    std::vector<uint64_t> seen_;  // every guest nonce punched
};

} // namespace netplay
