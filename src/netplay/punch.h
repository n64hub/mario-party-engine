// The hole punch: two players behind home routers reach each other without either forwarding a port. Written from scratch
// for the engine's netplay from the standard technique (RFC 5389's STUN for the public address, RFC 8445's connectivity
// checks for the punch), never from another project's code; docs/netplay.md, Joining without port forwarding.
//
// 1. gather(): each side opens one UDP socket and asks STUN servers which public address and port it leaves its router
//    from. Asking two servers tells whether the router keeps one port for every destination (most do: the punch works)
//    or gives each destination its own (a symmetric NAT: the punch cannot guess the port). Its own LAN address goes in
//    too, for two players behind the same router.
// 2. The two exchange what gather() found, encode()d as one line, through the room's mailbox (encrypted; that part is
//    the mailbox's, not this file's). The line carries a random nonce of each side's, which is what makes a probe theirs.
// 3. punch(): both send probes to every address of the other's, every interval_ms, at once. A side's own probe out
//    through its router opens it for answers from that address; once both have sent, a probe gets through each way. A
//    side is done when the other says it has heard it, and the address the peer's probes came from is its address: the
//    socket (not connect()ed: a guest's also hears the other guests of a 3-4 player match) is the UDP link the netplay
//    core runs on.
//
// A probe is 22 bytes starting "MPHP". The side done first may have the other still probing, waiting to hear that it
// was heard: the core hands every datagram it gets to punch_answer_late() first, which answers a probe and says to drop
// it. (Lingering in punch() instead would eat the core's first packets from a peer done sooner.)

#pragma once

#include "udp.h"

#include <cstdint>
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
    uint64_t nonce = 0;
    NatKind nat = NatKind::Unknown;
    std::vector<Addr> addrs; // public first, then LAN; at most kMaxCandidates
};
constexpr size_t kMaxCandidates = 8;

// One line, "mpp1 <nonce, 16 hex> <nat> <a.b.c.d:port>...", and back. decode() refuses anything else.
std::string encode(const Candidates& c);
bool decode(std::string_view line, Candidates& out);

// The STUN servers gather() asks when the caller names none, in order; docs/netplay.md names them.
extern const char* const kDefaultStunServers[];

struct GatherOptions {
    std::vector<Addr> stun_servers; // empty: kDefaultStunServers, looked up
    int per_server_ms = 1500;
};

// Asks the STUN servers from `sock` (open, carrying nothing else yet) until two have answered, and makes this side's
// Candidates with a fresh nonce.
Candidates gather(UdpSocket& sock, const GatherOptions& opt = {});

struct PunchOptions {
    int timeout_ms = 10000; // give up after this long without both ways working
    int interval_ms = 50;   // between rounds of probes (RFC 8445's Ta)
    bool probe = true;      // false: only answer what comes in (the router test's check that nothing gets in unasked)
};

struct PunchResult {
    bool ok = false;
    Addr peer;       // where the peer's probes came from: send to it on `sock` when ok
    std::string why; // when not ok: a sentence for the lobby, saying the game falls back to address:port
};

PunchResult punch(UdpSocket& sock, const Candidates& mine, const Candidates& theirs, const PunchOptions& opt = {});

// Whether a datagram is one of punch()'s probes.
bool punch_is_probe(const uint8_t* p, size_t n);

// For each datagram the punched socket gets after punch(): true when it is a probe, which the caller drops. A probe
// from the peer (its nonces, from one of its addresses) is answered to where it came from, saying it was heard, so a
// peer still punching is done too.
bool punch_answer_late(UdpSocket& sock, const uint8_t* p, size_t n, Addr from, const Candidates& mine,
                       const Candidates& theirs);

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

private:
    struct Peer {
        Candidates c;
        int64_t until = 0, next = 0;
        bool heard = false, done = false; // heard: a probe of theirs came (from `at`); done: they hear us too
        Addr at;
    };
    static constexpr size_t kMaxPeers = 16, kMaxSeen = 256;
    Candidates mine_;
    PunchOptions opt_;
    std::mutex m_;
    std::vector<Peer> peers_;
    std::vector<uint64_t> seen_;  // every guest nonce punched
};

} // namespace netplay
