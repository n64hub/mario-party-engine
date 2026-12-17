// punch.h says what this is.

#include "punch.h"

#include "stun.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace netplay {

const char* const kDefaultStunServers[] = {
    "stun.l.google.com:19302",
    "stun1.l.google.com:19302",
    "stun.cloudflare.com:3478",
    nullptr,
};

namespace {

constexpr uint8_t kMagic[4] = {'M', 'P', 'H', 'P'};
constexpr uint8_t kTypeProbe = 1;
constexpr uint8_t kFlagHeard = 1;
constexpr size_t kProbeSize = 22; // magic, type, flags, sender's nonce, receiver's nonce

const char* const kNatNames[] = {"unknown", "none", "cone", "symmetric", "nostun"};

void put64(uint8_t* p, uint64_t v) {
    for (int i = 7; i >= 0; i--, v >>= 8) p[i] = (uint8_t)v;
}
uint64_t get64(const uint8_t* p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; i++) v = v << 8 | p[i];
    return v;
}

// A candidate address: one host's, never 0.x, a multicast group (224/4) or a broadcast (240/4 and up), which a line
// from the mailbox could otherwise aim this side's probes at.
void add_unique(std::vector<Addr>& v, Addr a) {
    uint32_t top = a.ip >> 24;
    if (top == 0 || top >= 224 || a.port == 0 || v.size() >= kMaxCandidates) return;
    for (const Addr& x : v)
        if (x == a) return;
    v.push_back(a);
}

bool split_host_port(const char* spec, std::string& host, uint16_t& port) {
    const char* colon = strrchr(spec, ':');
    if (!colon) return false;
    unsigned long p = strtoul(colon + 1, nullptr, 10);
    if (p == 0 || p > 65535) return false;
    host.assign(spec, colon);
    port = (uint16_t)p;
    return true;
}

std::string why_failed(const Candidates& mine, const Candidates& theirs) {
    std::string who;
    if (mine.nat == NatKind::Symmetric && theirs.nat == NatKind::Symmetric) who = "Both routers";
    else if (mine.nat == NatKind::Symmetric) who = "Your router";
    else if (theirs.nat == NatKind::Symmetric) who = "The other player's router";
    if (!who.empty())
        return who + " gives each connection its own port (a symmetric NAT), so joining without port forwarding "
                     "could not get through. Join by address and port instead, with the host's port forwarded "
                     "(or opened by UPnP).";
    if (mine.nat == NatKind::NoStun || theirs.nat == NatKind::NoStun)
        return std::string(mine.nat == NatKind::NoStun ? "This PC" : "The other player's PC") +
               " could not reach a STUN server, so its public address is unknown. Join by address and port instead.";
    return "No reply got through the routers in time. Join by address and port instead, with the host's port "
           "forwarded (or opened by UPnP).";
}

} // namespace

const char* to_string(NatKind k) { return kNatNames[(size_t)k < 5 ? (size_t)k : 0]; }

std::string encode(const Candidates& c) {
    char head[48];
    snprintf(head, sizeof head, "mpp1 %016llx %s", (unsigned long long)c.nonce, to_string(c.nat));
    std::string s = head;
    for (size_t i = 0; i < c.addrs.size() && i < kMaxCandidates; i++) s += " " + to_string(c.addrs[i]);
    return s;
}

bool decode(std::string_view line, Candidates& out) {
    std::vector<std::string_view> words;
    size_t i = 0;
    while (i < line.size()) {
        while (i < line.size() && line[i] == ' ') i++;
        size_t start = i;
        while (i < line.size() && line[i] != ' ') i++;
        if (i > start) words.push_back(line.substr(start, i - start));
    }
    if (words.size() < 3 || words.size() > 3 + kMaxCandidates || words[0] != "mpp1" || words[1].size() != 16)
        return false;
    Candidates c;
    for (char ch : words[1]) {
        int d = ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : -1;
        if (d < 0) return false;
        c.nonce = c.nonce << 4 | (uint64_t)d;
    }
    size_t k = 0;
    while (k < 5 && words[2] != kNatNames[k]) k++;
    if (k == 5) return false;
    c.nat = (NatKind)k;
    for (size_t w = 3; w < words.size(); w++) {
        Addr a;
        if (!parse_addr(words[w], a)) return false;
        add_unique(c.addrs, a);
    }
    if (c.addrs.empty()) return false;
    out = std::move(c);
    return true;
}

Candidates gather(UdpSocket& sock, const GatherOptions& opt) {
    Candidates c;
    uint8_t nb[8];
    random_bytes(nb, sizeof nb);
    c.nonce = get64(nb);

    std::vector<Addr> servers = opt.stun_servers;
    if (servers.empty()) {
        for (const char* const* s = kDefaultStunServers; *s; s++) {
            std::string host;
            uint16_t port;
            Addr a;
            if (split_host_port(*s, host, port) && resolve(host.c_str(), port, a)) servers.push_back(a);
        }
    }

    std::vector<Addr> seen;
    for (Addr server : servers) {
        Addr mapped;
        if (stun_query(sock, server, mapped, opt.per_server_ms)) seen.push_back(mapped);
        if (seen.size() == 2) break;
    }

    const uint16_t port = sock.local_addr().port;
    const uint32_t lan_ip = local_ip_toward(servers.empty() ? Addr{0x08080808, 53} : servers[0]);
    const Addr lan{lan_ip, port};

    if (seen.empty()) c.nat = NatKind::NoStun;
    else if (seen[0] == lan) c.nat = NatKind::None;
    else if (seen.size() < 2) c.nat = NatKind::Unknown;
    else c.nat = seen[0] == seen[1] ? NatKind::Cone : NatKind::Symmetric;

    for (Addr a : seen) add_unique(c.addrs, a);
    add_unique(c.addrs, lan);
    return c;
}

bool punch_is_probe(const uint8_t* p, size_t n) {
    return n == kProbeSize && memcmp(p, kMagic, 4) == 0 && p[4] == kTypeProbe;
}

namespace {

void make_probe(uint8_t out[kProbeSize], const Candidates& mine, const Candidates& theirs, bool heard) {
    memcpy(out, kMagic, 4);
    out[4] = kTypeProbe;
    out[5] = heard ? kFlagHeard : 0;
    put64(out + 6, mine.nonce);
    put64(out + 14, theirs.nonce);
}

bool is_theirs(const uint8_t* p, size_t n, const Candidates& mine, const Candidates& theirs) {
    return punch_is_probe(p, n) && get64(p + 6) == theirs.nonce && get64(p + 14) == mine.nonce;
}

// Whether a probe came from one of the peer's own addresses (its IP: a router may give the probe another port). Every
// holder of the room code reads every line, nonces included, so the nonces alone would let one of them answer a
// guest's punch as the host from its own address, and have the guest's match go through it.
bool from_theirs(const Candidates& theirs, Addr from) {
    for (const Addr& a : theirs.addrs)
        if (a.ip == from.ip) return true;
    return false;
}

} // namespace

bool punch_answer_late(UdpSocket& sock, const uint8_t* p, size_t n, const Candidates& mine, const Candidates& theirs) {
    if (!punch_is_probe(p, n)) return false;
    if (is_theirs(p, n, mine, theirs)) {
        uint8_t probe[kProbeSize];
        make_probe(probe, mine, theirs, true);
        sock.send(probe, sizeof probe);
    }
    return true;
}

PunchResult punch(UdpSocket& sock, const Candidates& mine, const Candidates& theirs, const PunchOptions& opt) {
    PunchResult res;
    uint8_t probe[kProbeSize];
    bool heard = false; // a probe of theirs reached us: we know where they are
    Addr peer;
    const int64_t start = now_ms();
    int64_t next_round = start;

    for (;;) {
        const int64_t now = now_ms();
        if (now - start >= opt.timeout_ms) {
            res.why = why_failed(mine, theirs);
            return res;
        }
        if (now >= next_round) {
            make_probe(probe, mine, theirs, heard);
            if (heard) sock.send_to(peer, probe, sizeof probe);
            else if (opt.probe)
                for (Addr a : theirs.addrs) sock.send_to(a, probe, sizeof probe);
            next_round = now + opt.interval_ms;
        }
        uint8_t buf[64];
        Addr from;
        int n = sock.recv_from(buf, sizeof buf, from, (int)(next_round > now ? next_round - now : 0));
        if (n < 0) {
            res.why = "The network socket failed while joining. Join by address and port instead.";
            return res;
        }
        if (n == 0 || !is_theirs(buf, (size_t)n, mine, theirs) || !from_theirs(theirs, from)) continue;
        if (!heard) {
            heard = true;
            peer = from;
            next_round = now; // answer at once, saying we hear them
        }
        if (buf[5] & kFlagHeard) break; // they hear us too
    }

    // Our last probes said we hear them; send that twice more, so they are done without waiting on punch_answer_late.
    make_probe(probe, mine, theirs, true);
    for (int i = 0; i < 2; i++) sock.send_to(peer, probe, sizeof probe);
    if (!sock.connect(peer)) {
        res.why = "The network socket failed while joining. Join by address and port instead.";
        return res;
    }
    res.ok = true;
    res.peer = peer;
    return res;
}

PunchHost::PunchHost(Candidates mine, PunchOptions opt) : mine_(std::move(mine)), opt_(opt) {}

void PunchHost::add(const Candidates& theirs) {
    std::lock_guard<std::mutex> lock(m_);
    // A nonce is punched once for the room's life (a line posted again, after its punch is over, is not punched
    // again), and at most kMaxPeers at a time: each sends probes to up to 8 addresses for 10 s.
    for (uint64_t n : seen_)
        if (n == theirs.nonce) return;
    if (seen_.size() >= kMaxSeen || peers_.size() >= kMaxPeers) return;
    seen_.push_back(theirs.nonce);
    Peer p;
    p.c = theirs;
    p.next = now_ms();
    p.until = p.next + opt_.timeout_ms;
    peers_.push_back(std::move(p));
}

void PunchHost::tick(UdpSocket& sock) {
    std::lock_guard<std::mutex> lock(m_);
    const int64_t now = now_ms();
    uint8_t probe[kProbeSize];
    for (Peer& p : peers_) {
        if (p.done || now >= p.until || now < p.next) continue;
        make_probe(probe, mine_, p.c, p.heard);
        if (p.heard) sock.send_to(p.at, probe, sizeof probe);
        else if (opt_.probe)
            for (Addr a : p.c.addrs) sock.send_to(a, probe, sizeof probe);
        p.next = now + opt_.interval_ms;
    }
    // a guest's late probe is still answered for a minute after its punch's time is up
    for (size_t i = 0; i < peers_.size();) {
        if (now >= peers_[i].until + 60000) peers_.erase(peers_.begin() + (std::ptrdiff_t)i);
        else i++;
    }
}

bool PunchHost::take(UdpSocket& sock, const uint8_t* p, size_t n, Addr from) {
    if (!punch_is_probe(p, n)) return false;
    std::lock_guard<std::mutex> lock(m_);
    for (Peer& peer : peers_) {
        if (!is_theirs(p, n, mine_, peer.c) || !from_theirs(peer.c, from)) continue;
        if (!peer.heard) {
            peer.heard = true;
            peer.at = from;
        }
        if (p[5] & kFlagHeard) peer.done = true;
        uint8_t probe[kProbeSize];
        make_probe(probe, mine_, peer.c, true);
        sock.send_to(from, probe, sizeof probe);
        break;
    }
    return true;
}

} // namespace netplay
