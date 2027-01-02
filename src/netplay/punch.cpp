// punch.h says what this is.

#include "punch.h"

#include "stun.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

namespace netplay {

const char* const kDefaultStunServers[] = {
    "stun.l.google.com:19302",
    "stun1.l.google.com:19302",
    "stun.cloudflare.com:3478",
    nullptr,
};

namespace {

constexpr uint8_t kMagic[4] = {'M', 'P', 'H', 'P'};
// OLD is a version 1 game's only probe: its next byte is 1 when it has heard the other side. The others' is the number
// of the way asked about, by the asker's count.
enum Type : uint8_t { OLD = 1, ASK, ANSWER, TAKE, TAKEN };
constexpr size_t kProbeSize = 22; // magic, type, the way, sender's nonce, receiver's nonce

const char* const kNatNames[] = {"unknown", "none", "cone", "symmetric", "nostun"};

void put64(uint8_t* p, uint64_t v) {
    for (int i = 7; i >= 0; i--, v >>= 8) p[i] = (uint8_t)v;
}
uint64_t get64(const uint8_t* p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; i++) v = v << 8 | p[i];
    return v;
}

// A candidate address: one machine's (sendable()), as a line from the mailbox aims this side's probes at it.
void add_unique(std::vector<Addr>& v, Addr a) {
    if (!sendable(a, true) || v.size() >= kMaxCandidates) return;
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

bool has_ip6(const Candidates& c) {
    for (const Addr& a : c.addrs)
        if (a.is6()) return true;
    return false;
}

// " Tried: the internet (IPv4), the home network and IPv6." from the other side's addresses, and what IPv6 lacked.
std::string ways_tried(const Candidates& mine, const Candidates& theirs) {
    bool internet = false, shared = false, home = false;
    for (const Addr& a : theirs.addrs) {
        if (a.is6()) continue;
        if (shared_ip(a.ip)) shared = true;
        else (private_ip(a.ip) ? home : internet) = true;
    }
    const bool six = has_ip6(mine), their_six = has_ip6(theirs);
    std::vector<std::string> tried;
    if (internet) tried.push_back("the internet (IPv4)");
    if (shared) tried.push_back("the internet provider's own network");
    if (home) tried.push_back("the home network");
    if (six && their_six) tried.push_back("IPv6");
    if (tried.empty()) tried.push_back("nothing");
    std::string s = " Tried: ";
    for (size_t i = 0; i < tried.size(); i++) s += (i == 0 ? "" : i + 1 < tried.size() ? ", " : " and ") + tried[i];
    if (!six && !their_six) s += "; neither PC has IPv6";
    else if (!six) s += "; this PC has no IPv6";
    else if (!their_six) s += "; the other player's PC has no IPv6";
    return s + ".";
}

std::string why_failed(const Candidates& mine, const Candidates& theirs) {
    const std::string tried = ways_tried(mine, theirs);
    std::string who;
    if (mine.nat == NatKind::Symmetric && theirs.nat == NatKind::Symmetric) who = "Both routers";
    else if (mine.nat == NatKind::Symmetric) who = "Your router";
    else if (theirs.nat == NatKind::Symmetric) who = "The other player's router";
    if (!who.empty())
        return who + " gives each connection its own port (a symmetric NAT), so joining without port forwarding "
                     "could not get through. Join by the host's address instead, with their port forwarded "
                     "(or opened by UPnP)." + tried;
    if (mine.nat == NatKind::NoStun || theirs.nat == NatKind::NoStun)
        return std::string(mine.nat == NatKind::NoStun ? "This PC" : "The other player's PC") +
               " could not reach a STUN server, so its public address is unknown. Join by the host's address instead." + tried;
    return "No reply got through the routers in time. Join by the host's address instead, with their port "
           "forwarded (or opened by UPnP)." + tried;
}

} // namespace

const char* to_string(NatKind k) { return kNatNames[(size_t)k < 5 ? (size_t)k : 0]; }

std::string encode(const Candidates& c) {
    char head[48];
    snprintf(head, sizeof head, "mpp%d %016llx %s", c.version, (unsigned long long)c.nonce, to_string(c.nat));
    std::string s = head;
    if (c.version > 2) s += " " + (c.seal == no_seal ? std::string("-") : seal_key_text(c.seal));
    for (size_t i = 0; i < c.addrs.size() && i < kMaxCandidates; i++)
        if (c.version > 1 || !c.addrs[i].is6()) s += " " + to_string(c.addrs[i]);
    return s;
}

int line_version(std::string_view line) {
    if (line.substr(0, 3) != "mpp") return 0;
    int v = 0;
    size_t i = 3;
    for (; i < line.size() && i < 7 && line[i] >= '0' && line[i] <= '9'; i++) v = v * 10 + (line[i] - '0');
    return i < line.size() && line[i] == ' ' ? v : 0;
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
    if (words.size() < 3 || (words[0] != "mpp1" && words[0] != "mpp2" && words[0] != "mpp3") || words[1].size() != 16)
        return false;
    Candidates c;
    c.version = words[0][3] - '0';
    const size_t first = c.version > 2 ? 4 : 3;  // the addresses
    if (words.size() < first || words.size() > first + kMaxCandidates) return false;
    if (c.version > 2 && words[3] != "-" && !parse_seal_key(words[3], c.seal)) return false;
    for (char ch : words[1]) {
        int d = ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : -1;
        if (d < 0) return false;
        c.nonce = c.nonce << 4 | (uint64_t)d;
    }
    size_t k = 0;
    while (k < 5 && words[2] != kNatNames[k]) k++;
    if (k == 5) return false;
    c.nat = (NatKind)k;
    for (size_t w = first; w < words.size(); w++) {
        Addr a;
        if (!parse_addr(words[w], a) || (a.is6() && c.version == 1)) return false;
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

    uint32_t router_ip = 0;
    std::thread router;
    if (opt.router_ip) router = std::thread([&] { router_ip = opt.router_ip(); });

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
    if (opt.ipv6) {
        const Addr six = opt.ip6.is6() ? opt.ip6 : local_ip6();
        if (six.is6() && sock.open6(six)) add_unique(c.addrs, sock.local_addr6());
    }
    if (router.joinable()) router.join();
    // The port is a guess: most routers keep the PC's own when it is free, and only the provider's NAT is seen by STUN.
    if (shared_ip(router_ip)) add_unique(c.addrs, Addr{router_ip, port});
    return c;
}

bool punch_is_probe(const uint8_t* p, size_t n) {
    return n == kProbeSize && memcmp(p, kMagic, 4) == 0 && p[4] >= OLD && p[4] <= TAKEN;
}

namespace {

void send_probe(UdpSocket& sock, Addr to, uint8_t type, uint8_t way, uint64_t mine, uint64_t theirs) {
    uint8_t b[kProbeSize];
    memcpy(b, kMagic, 4);
    b[4] = type;
    b[5] = way;
    put64(b + 6, mine);
    put64(b + 14, theirs);
    sock.send_to(to, b, sizeof b);
}

bool is_theirs(const uint8_t* p, size_t n, const Candidates& mine, const Candidates& theirs) {
    return punch_is_probe(p, n) && get64(p + 6) == theirs.nonce && get64(p + 14) == mine.nonce;
}

// Whether both sides reach the internet from one public IPv4 address: one router's, or one provider's NAT.
bool same_public(const Candidates& mine, const Candidates& theirs) {
    for (const Addr& a : mine.addrs)
        for (const Addr& b : theirs.addrs)
            if (a.ip && a.ip == b.ip && !private_ip(a.ip)) return true;
    return false;
}

// Whether a probe came from where the peer can be: one of its own addresses (whatever the port: a router may give the
// probe another). Every holder of the room code reads every line, nonces included, so the nonces alone would let one
// of them answer a guest's punch as the host from its own address, and have the guest's match go through it.
//
// Between two homes behind one provider's NAT a probe can come from the other's router's address inside it, which its
// line names only when UPnP told it. So 100.64.0.0/10 is taken too, but only when the two lines share a public address
// and the probe came in the way this PC reaches the internet. That lets nobody new in: whoever can send from 100.64.x
// inside that NAT leaves it by the same public address, which the line names already. With different public addresses
// it stays refused, and so does a VPN that numbers its PCs from 100.64 (its own network card, and people from
// anywhere), so no holder of the code out there can answer as the host.
bool from_theirs(const Candidates& mine, const Candidates& theirs, Addr from) {
    for (const Addr& a : theirs.addrs)
        if (a.same_host(from)) return true;
    return shared_ip(from.ip) && same_public(mine, theirs) &&
           local_ip_toward(from) == local_ip_toward(Addr{0x08080808, 53});
}

} // namespace

bool punch_answer_late(UdpSocket& sock, const uint8_t* p, size_t n, Addr from, const Candidates& mine,
                       const Candidates& theirs) {
    if (!punch_is_probe(p, n)) return false;
    if ((p[4] == ASK || p[4] == TAKE) && is_theirs(p, n, mine, theirs) && from_theirs(mine, theirs, from))
        send_probe(sock, from, p[4] == ASK ? ANSWER : TAKEN, p[5], mine.nonce, theirs.nonce);
    return true;
}

Punch::Punch(const Candidates& mine, const Candidates& theirs, const PunchOptions& opt)
    : mine_(mine), theirs_(theirs), opt_(opt) {
    for (const Addr& a : theirs.addrs) ways_.push_back({a});
}

void Punch::send(UdpSocket& sock, uint8_t type, size_t way, Addr to) const {
    send_probe(sock, to, type, (uint8_t)way, mine_.nonce, theirs_.nonce);
}

void Punch::heard_from(Addr from) {
    for (const Way& w : ways_)
        if (w.addr == from) return;
    if (ways_.size() < kMaxWays) ways_.push_back({from});
}

std::vector<Addr> Punch::working() const {
    std::vector<Addr> out;
    for (const Way& w : ways_)
        if (w.works) out.push_back(w.addr);
    return out;
}

void Punch::tick(UdpSocket& sock, int64_t now) {
    if (now < next_) return;
    next_ = now + opt_.interval_ms;
    if (theirs_.version == 1) {
        if (done_) return;
        if (heard_old_) send(sock, OLD, 1, peer_);
        else if (opt_.probe)
            for (const Way& w : ways_) send(sock, OLD, 0, w.addr);
        return;
    }
    if (opt_.probe)
        for (size_t i = 0; i < ways_.size(); i++)
            if (!ways_[i].works) send(sock, ASK, i, ways_[i].addr);
    if (chosen_ < ways_.size() && !done_) send(sock, TAKE, chosen_, ways_[chosen_].addr);
}

bool Punch::take(UdpSocket& sock, const uint8_t* p, size_t n, Addr from) {
    if (!is_theirs(p, n, mine_, theirs_) || !from_theirs(mine_, theirs_, from)) return false;
    const uint8_t type = p[4], way = p[5];
    if ((type == OLD) != (theirs_.version == 1)) return true;
    const bool chooser = mine_.nonce > theirs_.nonce;
    const bool from_way = way < ways_.size() && ways_[way].addr == from;  // (for ANSWER and TAKEN: our count)
    switch (type) {
    case OLD:
        if (!heard_old_) {
            heard_old_ = true;
            peer_ = from;
        }
        if (way & 1) done_ = true;
        send(sock, OLD, 1, from);
        break;
    case ASK:
        heard_from(from);
        send(sock, ANSWER, way, from);
        break;
    case ANSWER:
        if (!from_way) break;  // it came back another way than it went: that one is asked for itself
        ways_[way].works = true;
        if (chooser && chosen_ == kMaxWays) {
            chosen_ = way;
            send(sock, TAKE, way, from);
        }
        break;
    case TAKE:
        if (chooser) break;
        if (!done_) peer_ = from;
        done_ = true;
        send(sock, TAKEN, way, from);
        break;
    case TAKEN:
        if (!chooser || way != chosen_ || !from_way) break;
        done_ = true;
        peer_ = from;
        break;
    }
    return true;
}

PunchResult punch(UdpSocket& sock, const Candidates& mine, const Candidates& theirs, const PunchOptions& opt) {
    PunchResult res;
    Punch p(mine, theirs, opt);
    const int64_t give_up = now_ms() + opt.timeout_ms;
    while (!p.done()) {
        const int64_t now = now_ms();
        if (now >= give_up) {
            res.why = why_failed(mine, theirs);
            return res;
        }
        p.tick(sock, now);
        uint8_t buf[64];
        Addr from;
        int n = sock.recv_from(buf, sizeof buf, from, opt.interval_ms < 10 ? opt.interval_ms : 10);
        if (n < 0) {
            res.why = "The network socket failed while joining. Join by the host's address instead.";
            return res;
        }
        if (n > 0) p.take(sock, buf, (size_t)n, from);
    }
    res.ok = true;
    res.peer = p.peer();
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
    peers_.push_back(Peer{now_ms() + opt_.timeout_ms, Punch(mine_, theirs, opt_)});
}

void PunchHost::tick(UdpSocket& sock) {
    std::lock_guard<std::mutex> lock(m_);
    const int64_t now = now_ms();
    for (Peer& p : peers_)
        if (now < p.until) p.punch.tick(sock, now);
    // a guest's late probe is still answered for a minute after its punch's time is up
    for (size_t i = 0; i < peers_.size();) {
        if (now >= peers_[i].until + 60000) peers_.erase(peers_.begin() + (std::ptrdiff_t)i);
        else i++;
    }
}

bool PunchHost::take(UdpSocket& sock, const uint8_t* p, size_t n, Addr from) {
    if (!punch_is_probe(p, n)) return false;
    std::lock_guard<std::mutex> lock(m_);
    for (Peer& peer : peers_)
        if (peer.punch.take(sock, p, n, from)) break;
    return true;
}

std::vector<Addr> PunchHost::also_at(Addr at) {
    std::lock_guard<std::mutex> lock(m_);
    for (Peer& peer : peers_) {
        if (!peer.punch.done() || peer.punch.peer() != at) continue;
        std::vector<Addr> out;
        for (const Addr& a : peer.punch.working())
            if (a != at) out.push_back(a);
        return out;
    }
    return {};
}

} // namespace netplay
