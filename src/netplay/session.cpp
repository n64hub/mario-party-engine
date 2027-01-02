// Netplay's core: netplay.h says what it does; docs/netplay.md how to run it.
//
// From drwienerful's mario-party-netplay-handover (native/mp3_netplay/netplay.c: the lockstep, the host's compare,
// the repair and the restart; docs/netplay-lobby-v2.md), Copyright (C) 2026 drwienerful, GPL-3.0-or-later. His
// network modes (Host, Golf, Auto golf), chat and mod downloads are left out: this is his Fair mode.
//
// The packets (all little-endian; every one starts with the head below and is at most 1400 bytes):
//   HELLO     guest -> host   a ping sample; asks for a seat
//   PONG      host -> guest   the sample back, the seat it has
//   BLOB      either way      a piece of a blob: the guest's game set, the host's START (delay, ports, play aspect,
//                             options, save) or RESTART (the turn save)
//   BLOB_ACK  either way      how much of a blob arrived, in order
//   JOIN      guest -> host   its ping (the 90th percentile of 25 samples) and its window's shape, once its game set
//                             is sent
//   VERDICT   host -> guest   accepted, or refused with a line for each thing that differs
//   INPUT     guest -> host   its reports the host hasn't acknowledged (first, for RELAY), its fingerprints, how
//                             far it has the others' reports; its timing (for the delays and the pace); a repair's
//                             outcome; the other guests it has no straight link to (PEER), so the host sets their
//                             delays for the way through it
//   FRAME     host -> guest   every other seat's reports the guest hasn't acknowledged (the host's own and the
//                             other guests'); the guest's input delay; its timing; a dump request; a repair's frame;
//                             the match's end
//   RSYNC     either way      a repair's questions (guest) and answers (host)
//   BYE       either way      the match is over
//   RELAY     host -> guest   another guest's reports, passed on by the host's receiving thread the moment its INPUT
//                             comes (FRAME carries them too, later)
//   PEER      guest -> guest  in a match of 3-4, straight to each other guest: how far it has that guest's reports,
//                             and its own newest reports that guest hasn't (the host's RELAY and FRAME carry them
//                             too, so a pair whose link never opens plays on through the host)
//
// The head's key is the room's key (Config::key) on HELLO and PONG only. Every other packet's is the room's key XOR its
// seat's secret: a random 64-bit number the host makes when it gives a guest its seat, and sends in PONG to that
// guest's address alone. So a packet for or from a seat is believed only with that seat's secret: another player in
// the room, or anyone with the room's key who can't see that seat's packets, can't speak for it, move it to another
// address or play its host (docs/netplay.md, What the network can and can't do). A PEER's is the room's key XOR the
// pair's secret, which the host makes for every two guests and sends in each one's START: only those two have it.
#include "netplay.h"
#include "places.h"
#include "punch.h"  // punch_is_probe
#include "stun.h"  // random_bytes

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <mutex>
#include <thread>

namespace netplay {

bool Inputs::operator==(const Inputs& o) const {
    if (facts != o.facts || age != o.age) {
        return false;
    }
    for (int p = 0; p < PORTS; p++) {
        if (err[p] != o.err[p]) {
            return false;
        }
        for (int r = 0; r < READS; r++) {
            if (pads[p][r] != o.pads[p][r]) {
                return false;
            }
        }
    }
    return true;
}

namespace {

constexpr uint32_t MAGIC = 0x504E504Du;  // "MPNP"
// 3: the seat's secret in the key; 4: a report's facts' age; 5: PEER; 6: IPv6 addresses in START; 7: AGAIN;
// 8: the state outside RDRAM in RSYNC
constexpr uint8_t VERSION = 8;
constexpr uint32_t RING = 256;           // frames of reports, fingerprints and agreed frames kept
// Every packet repeats all the reports the other side hasn't confirmed (runs of one report, packed), as many as fit
// in one datagram, and up to 30 fingerprints (8 bytes each).
constexpr uint32_t DIGS_PER_PKT = 30;
constexpr uint32_t MAX_DELAY = 60;
// The timing is summed up once a window of frames: each seat's slack (how early its reports come, at the copy that
// needs them first) sets its delay, and the copies' lead on each other the pace.
constexpr uint32_t WINDOW = 30;
constexpr uint32_t RAISE_OVER = 20;       // windows: a delay goes up to what the last ones needed, but for a few hitches
constexpr uint32_t LOWER_OVER = 40;       // and comes down to what these needed
constexpr int64_t HITCH_US = 30000;       // how far past the usual need the 2nd worst window counts; the 3rd twice that...
constexpr uint32_t LOWER_LEAST = 8;       // windows seen before a delay comes down
constexpr uint32_t LOWER_SOON = 2;        // or these, when it has FAR_TOO_LONG frames to spare or more
constexpr uint32_t FAR_TOO_LONG = 4;
constexpr int64_t SLACK_MARGIN_US = 2000;
constexpr int32_t NO_SLACK = INT32_MAX;
constexpr int32_t NO_LEAD = INT32_MIN;
constexpr size_t MAX_PACKET = 1400 - PacketSeal::OVERHEAD;  // 1400 bytes on the network, sealed or not
constexpr int HS_SAMPLES = 25;           // ping samples before joining
constexpr uint32_t CHUNK = 1024;         // a blob's piece
constexpr uint32_t BLOB_WINDOW = 8;      // pieces sent ahead of the acknowledged ones
constexpr uint32_t MAX_BLOB = 1u << 20;
constexpr int64_t RESEND_MS = 10;
// A guest's link to another guest is live while its PEERs come (heard within LINK_LIVE_MS): it gets one with each new
// report and every RESEND_MS. One not heard yet (or no more) gets a small one every LINK_PROBE_MS, which opens the
// routers on the way and asks for nothing back: the most a host can point at an address of its choosing.
constexpr int64_t LINK_LIVE_MS = 1000;
constexpr int64_t LINK_PROBE_MS = 100;
constexpr size_t LINK_PROBE_BYTES = 64;  // the reports in one such, of its last LINK_PROBE_SPAN frames at most
constexpr uint32_t LINK_PROBE_SPAN = 4;
constexpr int64_t LINK_WAIT_MS = 1500;   // a guest link not heard by then goes through the host (said, and its delay)
constexpr uint32_t LINK_SPAN = 64;       // a live link's PEER: the reports of the last LINK_SPAN frames at most
constexpr int64_t HOST_HEARD_MS = 2000;  // a guest heard the host within this: the host is there
constexpr int64_t HOST_ENDS_MS = 5000;   // and it waits this much longer than the host for a player who is gone
constexpr int WAIT_STEP_MS = 1;          // a frame waiting for a report: steps this long, woken at once by a packet
constexpr int64_t HOLD_AFTER_MS = 50;    // a wait this long shows the hold
constexpr int64_t HOLD_EVERY_MS = 16;
constexpr int64_t WAIT_SAY_MS = 2000;    // a wait this long says who it is for (Game::waiting)
constexpr int64_t AGAIN_EVERY_MS = 200;  // the room starting again calls a player it hasn't heard this often
constexpr uint32_t AGAIN_GENS = 16;      // the generations between two starts of a match (more than MAX_RESTARTS)
// Repair (his Lobby v2 group 7).
constexpr uint32_t RS_TRIES = 3;
constexpr uint32_t RS_CHECK = 60;        // frames a repair must hold before its tries are given back
constexpr int64_t RS_GIVE_UP_MS = 20000;
constexpr uint32_t RS_MAX_AREAS = 100;   // more differ than this (3 MB): restart instead
// Area hashes in one RSYNC: 8 MB's 256 and the registers' go in three, a bigger game's memory (16 MB
// at most) in more.
constexpr uint32_t RS_AREAS_PER_PKT = 128;
uint32_t rs_parts(uint32_t areas) { return (areas + RS_AREAS_PER_PKT - 1) / RS_AREAS_PER_PKT; }
constexpr uint32_t RS_PER_PKT = 5;       // pieces in one RSYNC
// The processes whose calls two builds compare: what one RSYNC has room for. A game has 40 or so; past these, the
// registers alone tell.
constexpr size_t RS_PLACES = 120;
constexpr uint32_t RS_ASK = 30;          // pieces asked for in one RSYNC
constexpr uint32_t RS_ASKS_AT_ONCE = 4;  // RSYNCs asking for pieces each resend
constexpr uint32_t MAX_RESTARTS = 3;
constexpr uint32_t NO_FRAME = 0xFFFFFFFFu;
constexpr size_t KEY_AT = 8;        // the key's place in the head
constexpr size_t MAX_INBOX = 4096;  // datagrams waiting for the frame's thread (a stalled game); more are dropped

enum Type : uint8_t { HELLO = 1, PONG, BLOB, BLOB_ACK, JOIN, VERDICT, INPUT, FRAME, RSYNC, BYE, RELAY, PEER, AGAIN };
enum BlobId : uint8_t { BLOB_SET = 1, BLOB_START = 2, BLOB_RESTART = 3 };

// A window shape on the wire: a float's bits, so that every copy plays by the very same number. One that is no
// picture's shape (4:3 to 4:1) is none, 0.
uint32_t aspect_bits(float a) {
    uint32_t b = 0;
    std::memcpy(&b, &a, 4);
    return b;
}

float aspect_of(uint32_t bits) {
    float a = 0.0f;
    std::memcpy(&a, &bits, 4);
    return (a >= 4.0f / 3.0f - 0.001f && a <= 4.0f) ? a : 0.0f;
}
enum RsKind : uint8_t { RS_AREAS = 1, RS_DIFF, RS_ASK_PFP, RS_PFP, RS_ASK_PCS, RS_PCS, RS_LAST, RS_ASK_WAS, RS_WAS };
enum EndCode : uint8_t { END_NONE = 0, END_LEFT = 1, END_TIMEOUT = 2, END_DESYNC = 3 };
constexpr uint16_t TOO_MANY = 0xFFFF;

struct Writer {
    uint8_t buf[MAX_PACKET + 64];
    size_t n = 0;
    bool over = false;
    void bytes(const void* p, size_t len) {
        if (n + len > MAX_PACKET) {
            over = true;
            return;
        }
        std::memcpy(buf + n, p, len);
        n += len;
    }
    void u8(uint8_t v) { bytes(&v, 1); }
    void u16(uint16_t v) {
        uint8_t b[2] = {uint8_t(v), uint8_t(v >> 8)};
        bytes(b, 2);
    }
    void u32(uint32_t v) {
        uint8_t b[4] = {uint8_t(v), uint8_t(v >> 8), uint8_t(v >> 16), uint8_t(v >> 24)};
        bytes(b, 4);
    }
    void u64(uint64_t v) {
        u32(uint32_t(v));
        u32(uint32_t(v >> 32));
    }
    void text(const std::string& s) {
        size_t len = std::min<size_t>(s.size(), 255);
        u8(uint8_t(len));
        bytes(s.data(), len);
    }
    size_t room() const { return MAX_PACKET - n; }
};

struct Reader {
    const uint8_t* p;
    size_t n;
    size_t at = 0;
    bool bad = false;
    Reader(const uint8_t* data, size_t size) : p(data), n(size) {}
    const uint8_t* take(size_t len) {
        if (bad || n - at < len) {
            bad = true;
            return nullptr;
        }
        const uint8_t* q = p + at;
        at += len;
        return q;
    }
    uint8_t u8() {
        const uint8_t* q = take(1);
        return q ? q[0] : 0;
    }
    uint16_t u16() {
        const uint8_t* q = take(2);
        return q ? uint16_t(q[0] | (q[1] << 8)) : 0;
    }
    uint32_t u32() {
        const uint8_t* q = take(4);
        return q ? uint32_t(q[0]) | (uint32_t(q[1]) << 8) | (uint32_t(q[2]) << 16) | (uint32_t(q[3]) << 24) : 0;
    }
    uint64_t u64() {
        uint64_t lo = u32();
        return lo | (uint64_t(u32()) << 32);
    }
    std::string text() {
        size_t len = u8();
        const uint8_t* q = take(len);
        return q ? std::string(reinterpret_cast<const char*>(q), len) : std::string();
    }
    size_t left() const { return bad ? 0 : n - at; }
};

// A recording's frame: the facts, the pads, the errors, then (from version 3) the facts' age.
void write_inputs(Writer& w, const Inputs& in) {
    w.u32(in.facts);
    for (int p = 0; p < PORTS; p++) {
        for (int r = 0; r < READS; r++) {
            w.u32(in.pads[p][r]);
        }
    }
    for (int p = 0; p < PORTS; p++) {
        w.u32(in.err[p]);
    }
    w.u32(in.age);
}

Inputs read_inputs(Reader& r, bool with_age) {
    Inputs in;
    in.facts = r.u32();
    for (int p = 0; p < PORTS; p++) {
        for (int k = 0; k < READS; k++) {
            in.pads[p][k] = r.u32();
        }
    }
    for (int p = 0; p < PORTS; p++) {
        in.err[p] = r.u32();
    }
    if (with_age) {
        in.age = r.u32();
    }
    return in;
}

// A report packed: a mask of its words that aren't 0, then those words (most are 0: the unused controllers, the
// facts, a pad at rest).
void input_words(const Inputs& in, uint32_t* w) {
    int i = 0;
    w[i++] = in.facts;
    for (int p = 0; p < PORTS; p++) {
        for (int r = 0; r < READS; r++) {
            w[i++] = in.pads[p][r];
        }
    }
    for (int p = 0; p < PORTS; p++) {
        w[i++] = in.err[p];
    }
    w[i++] = in.age;
}

size_t packed_size(const Inputs& in) {
    uint32_t w[INPUT_WORDS];
    input_words(in, w);
    size_t n = 2;
    for (uint32_t v : w) {
        n += v ? 4 : 0;
    }
    return n;
}

void write_packed(Writer& w, const Inputs& in) {
    static_assert(INPUT_WORDS <= 16, "the mask is 16 bits");
    uint32_t v[INPUT_WORDS];
    input_words(in, v);
    uint16_t mask = 0;
    for (int i = 0; i < INPUT_WORDS; i++) {
        mask |= v[i] ? uint16_t(1u << i) : 0;
    }
    w.u16(mask);
    for (int i = 0; i < INPUT_WORDS; i++) {
        if (v[i]) w.u32(v[i]);
    }
}

Inputs read_packed(Reader& r) {
    uint16_t mask = r.u16();
    uint32_t v[INPUT_WORDS] = {};
    for (int i = 0; i < INPUT_WORDS; i++) {
        if (mask & (1u << i)) v[i] = r.u32();
    }
    Inputs in;
    int i = 0;
    in.facts = v[i++];
    for (int p = 0; p < PORTS; p++) {
        for (int k = 0; k < READS; k++) {
            in.pads[p][k] = v[i++];
        }
    }
    for (int p = 0; p < PORTS; p++) {
        in.err[p] = v[i++];
    }
    in.age = v[i++];
    return in;
}

uint64_t area_hash(const uint8_t* copy, uint32_t b) {
    return hash_words(copy + static_cast<size_t>(b) * BUCKET_SIZE, BUCKET_SIZE, 0x9E3779B97F4A7C15ull ^ b);
}

// A blob being sent: pieces from the acknowledged point on, a window at a time.
struct BlobOut {
    bool active = false;
    uint8_t id = 0;
    uint32_t gen = 0;
    std::vector<uint8_t> data;
    uint32_t acked = 0;
    bool got_ack = false;
    int64_t sent = 0;
    void start(uint8_t blob, uint32_t g, std::vector<uint8_t> bytes) {
        active = true;
        id = blob;
        gen = g;
        data = std::move(bytes);
        acked = 0;
        got_ack = false;
        sent = 0;
    }
    bool done() const { return active && got_ack && acked >= data.size(); }
};

// A blob being received, in order.
struct BlobIn {
    uint8_t id = 0;
    uint32_t gen = 0;
    bool started = false;
    bool complete = false;
    uint32_t total = 0;
    std::vector<uint8_t> data;
};

struct Ring {
    std::vector<uint32_t> tag = std::vector<uint32_t>(RING, NO_FRAME);
    bool has(uint32_t f) const { return tag[f % RING] == f; }
    void clear() { std::fill(tag.begin(), tag.end(), NO_FRAME); }
};

struct InputRing : Ring {
    std::vector<Inputs> v = std::vector<Inputs>(RING);
    void put(uint32_t f, const Inputs& in) {
        tag[f % RING] = f;
        v[f % RING] = in;
    }
    const Inputs& get(uint32_t f) const { return v[f % RING]; }
};

struct SumRing : Ring {
    std::vector<uint64_t> v = std::vector<uint64_t>(RING);
    void put(uint32_t f, uint64_t s) {
        tag[f % RING] = f;
        v[f % RING] = s;
    }
    uint64_t get(uint32_t f) const { return v[f % RING]; }
};

// One seat's reports, by the frame each is for, and when each came (this machine's steady clock, us).
struct Reports : InputRing {
    std::vector<int64_t> at = std::vector<int64_t>(RING, 0);
    uint32_t upto = 0;  // every frame below this has its report here
    void take(uint32_t f, const Inputs& in, int64_t when) {
        if (f < upto || f >= upto + RING || has(f)) {
            return;
        }
        put(f, in);
        at[f % RING] = when;
        while (has(upto)) {
            upto++;
        }
    }
    void reset(uint32_t start, const Inputs& start_report, int64_t when) {
        clear();
        upto = 0;
        for (uint32_t f = 0; f < start; f++) {
            take(f, start_report, when);
        }
    }
};

// Reports [first, upto) of one seat, as runs of one report, as many runs as fit in `budget` bytes.
void write_reports(Writer& w, const Reports& r, uint32_t first, uint32_t upto, size_t budget) {
    size_t end = w.n + std::min(budget, w.room());
    w.u32(first);
    size_t count_at = w.n;
    w.u8(0);
    uint8_t runs = 0;
    for (uint32_t f = first; f < upto && runs < 255;) {
        const Inputs& in = r.get(f);
        uint32_t len = 1;
        while (f + len < upto && len < 255 && r.get(f + len) == in) {
            len++;
        }
        if (w.n + 1 + packed_size(in) > end) {
            break;
        }
        w.u8(uint8_t(len));
        write_packed(w, in);
        runs++;
        f += len;
    }
    if (!w.over) {
        w.buf[count_at] = runs;
    }
}

// The reports write_reports wrote, into `to` (null: read past them).
void read_reports(Reader& r, Reports* to, int64_t when) {
    uint32_t f = r.u32();
    uint8_t runs = r.u8();
    for (uint8_t i = 0; i < runs && !r.bad; i++) {
        uint8_t len = r.u8();
        Inputs in = read_packed(r);
        if (r.bad) {
            return;
        }
        for (uint8_t k = 0; k < len; k++, f++) {
            if (to) to->take(f, in, when);
        }
    }
}

// A frame position in thousandths of a frame, and the difference of two (they wrap).
int32_t pos_diff(uint32_t a, uint32_t b) { return int32_t(a - b); }

}  // namespace

// Everything about one other copy: on the host, a guest (by seat); on a guest, [0] is the host and the others (by
// seat) the other guests, linked straight (PEER).
struct Peer {
    bool known = false;
    Addr addr;
    uint32_t boot = 0;    // host: the number this guest's copy made for itself as it connected (0: not heard)
    uint64_t secret = 0;  // its seat's (on a guest, peers[0]'s is this copy's own seat's, another guest's the pair's)
    int64_t heard = 0;
    // a guest's link to another guest: when its last PEER came (0: none yet) and when this copy last sent one, and
    // whether the address the host gave can be sent to (else only once that guest's PEER comes); its have[seat] is
    // how far it has this copy's reports, sent_upto[seat] how far the last PEER to it went
    int64_t link_heard = 0, link_sent = 0;
    int64_t addr_heard = 0;  // its last PEER from addr itself
    bool link_to = false, link_told = false;  // told: the log said it hasn't opened
    // connecting (guest): the round trips, and when the host first answered
    std::vector<int64_t> pongs;
    bool answered = false;
    uint32_t answered_at = 0;
    // connecting (host)
    uint32_t ping = 0;
    bool ping_known = false;
    float aspect = 0.0f;  // its window's shape (0: none)
    BlobIn set_in;
    bool accepted = false, refused = false;
    std::vector<std::string> refusal;
    BlobOut start_out, restart_out;
    uint32_t floor = 0;     // host: its player's input delay setting (0: Auto), the least delay its seat gets
    // the lockstep (host, about this guest)
    uint32_t have[MAX_SEATS] = {};       // it has seat r's reports for every frame below have[r]
    uint32_t sent_upto[MAX_SEATS] = {};  // how far the last FRAME to it went, by seat: more goes out at once
    SumRing dig;
    uint32_t dig_upto = 0;
    uint32_t cmp_next = 0;
    uint32_t same_upto = 0;   // the last frame its fingerprint was the host's at, and one
    PlaceLog::Gaps gaps_out;  // the frames it was out of step, before each repair it took
    int64_t sent = 0;
    // its timing. Host: its slack for each seat's reports (us, the least in its last window, NO_SLACK: none), and
    // the frame that window ended on. Both: how far ahead this copy is when that copy's packets come (lead_in, the
    // least in this window, lead_in_last the last window's) and what that copy measures of this one's (lead_out),
    // in thousandths of a frame: their difference is twice the frames that copy runs ahead.
    int32_t slack[MAX_SEATS] = {};
    uint32_t slack_end = 0;
    bool slack_known = false;
    int32_t lead_in = NO_LEAD, lead_in_last = NO_LEAD, lead_out = NO_LEAD;
    // repair (host)
    uint32_t rs_tries = 0, rs_last = 0;
    bool said_desync = false;
};

struct Session::State {
    Game game;
    Config cfg;
    UdpSocket sock;
    std::function<bool(UdpSocket&, const uint8_t*, size_t)> drop;
    bool handed = false;  // the socket came from use_socket
    std::string error;
    std::vector<std::string> refusal;
    GameSet mine;  // this copy's game set
    Stats stats;
    FILE* log = nullptr;
    std::vector<std::string> early;  // lines said before the log file could be named
    bool host = false;
    int seat = 0;
    int seats = 2;
    // The input delay: this copy's report at frame t is for frame t + delay. Each seat has its own, and moves it
    // toward the one the host wants for it (want): up by repeating its last report, down by leaving out a frame's
    // report that is the same as the last. Every seat's first `start_delay` frames are start reports.
    uint32_t delay = 2, want = 2, start_delay = 2;
    float play_aspect = 0.0f;  // the window shape the match plays by (Session::play_aspect)
    uint8_t pmap[PORTS] = {};  // per game port: 0 none, else seat * 4 + controller + 1
    uint32_t match_gen = 0;    // restarts so far: packets of another match are dropped
    bool started = false;
    bool ended = false;
    bool starts_again = false;  // ended, to start again (Result::Again)
    uint32_t again_gen = 0;     // with this generation
    uint32_t boot = 0;          // guest: Peer::boot
    bool party_saved = false;   // the match's save holds its party (Session::go_on)
    int64_t last_wait_said = 0;
    uint32_t left_again = 0;    // host, starting again: the players who left meanwhile, a bit by seat
    bool cur_seat_key = false;  // the packet being handled carries its seat's secret
    Peer peers[MAX_SEATS];
    // the lockstep
    uint32_t played = 0;       // frames played: the next is this
    Reports reps[MAX_SEATS];   // every seat's reports, this one's own too
    InputRing agreed;
    uint32_t agreed_upto = 0;  // every agreed frame below this is made
    uint32_t rep_acked = 0;    // guest: the host has its reports below this
    SumRing my_dig;            // own fingerprints' sums by frame
    uint32_t dig_made = 0, dig_acked = 0;
    int64_t sent = 0;
    uint32_t sent_rep = 0, sent_dig = 0;
    // timing: when this frame and the last were asked for (us), the frame time (measured), this copy's slack for
    // each seat's reports (us, the least this window and the last's), the pace (us to add to frames)
    int64_t ask_us = 0, prev_ask_us = 0;
    uint32_t ask_t = 0;
    int64_t period_us = 16667;
    int64_t links_since = 0;  // guest: when its links to the other guests started (ms)
    std::vector<int64_t> gaps;
    int32_t win_slack[MAX_SEATS] = {}, last_slack[MAX_SEATS] = {};
    uint32_t last_slack_end = 0;
    bool last_slack_known = false;
    int64_t pace_left_us = 0, pace_now_us = 0;
    uint32_t host_pos_seen = 0;  // guest: the host's position on the newest FRAME
    bool host_pos_known = false;
    // host: the delay each seat should have, and the tuning of it
    uint32_t want_delay[MAX_SEATS] = {};
    uint32_t changed_at[MAX_SEATS] = {};
    bool via_host[MAX_SEATS][MAX_SEATS] = {};  // host: two guests with no straight link (their INPUT says so)
    int64_t needed[MAX_SEATS][LOWER_OVER] = {};  // the delay each of the last windows needed (us), a ring
    uint32_t windows[MAX_SEATS] = {};            // how many it was given
    // the packets, taken off the socket as they come by a thread of their own (so a packet's time is when it came,
    // not when the frame looked), and handled on the frame's thread
    struct Datagram {
        std::vector<uint8_t> bytes;
        Addr from;
        int64_t at = 0;
    };
    std::mutex in_mu;
    std::condition_variable in_cv;
    std::deque<Datagram> inbox;
    std::atomic<bool> in_stop{false};
    std::thread in_thread;
    bool in_on = false;
    int64_t cur_at = 0;        // when the packet being handled came
    bool cur_checked = false;  // it went through drop already (on the receiving thread)
    // The host's relay: the receiving thread passes a guest's reports on to the other guests at once, to the
    // addresses the frame's thread last knew (sync_relay)
    std::mutex fwd_mu;
    bool fwd_on = false;
    bool fwd_over = false;     // the match has ended: a player who comes back too late is told (say_over)
    bool said_bye = false;     // this program closes, and the others know (bye_if_quitting)
    uint32_t fwd_gen = 0;
    bool fwd_known[MAX_SEATS] = {};
    Addr fwd_addr[MAX_SEATS];
    uint64_t fwd_secret[MAX_SEATS] = {};
    // the fingerprint
    std::vector<NoiseRange> noise;
    std::vector<Range> dynamic;
    Mask mask;
    Digest digest;
    uint8_t* rdram = nullptr;  // this frame's (repair writes into it)
    Game::Outside outside;     // and what is outside it
    PlaceLog place_log;
    std::vector<uint8_t> snaps;
    std::vector<uint32_t> snap_frame;
    uint32_t dump_req = 0;     // frame + 1 every copy saves (host: asked; guest: heard)
    bool dumped = false;
    // repair, host
    uint32_t rs_seq = 0, rs_at = 0;
    int rs_seat = -1;
    uint32_t rs_from = 0;  // the first frame not known to be in step
    bool rs_have = false;
    bool rs_same_calls = false;  // the guest's processes sleep in the same calls, as another build tells it
    std::vector<uint8_t> rs_mem;
    std::vector<uint64_t> rs_area, rs_their;
    Game::Outside rs_outside;  // at the repair's frame: the host may play on past it
    std::vector<PlaceLog::Last> rs_last_at;
    uint32_t rs_their_got = 0;
    int rs_ndiff = -1;
    std::vector<uint32_t> rs_diff;
    // repair, guest
    uint32_t g_rs_seq = 0, g_rs_at = 0;  // the repair it was told of (0: none)
    uint32_t g_rs_from = 0;
    PlaceLog::Gaps gaps_out;  // the frames before each repair it took
    uint32_t g_rs_done = 0, g_rs_ok = 0, g_rs_bytes = 0, g_rs_missed = 0;
    bool g_diff_known = false;
    std::vector<uint32_t> g_diff;
    std::vector<uint64_t> g_diff_hash;
    std::vector<bool> g_pfp_got;
    std::vector<uint8_t> g_need, g_got;
    uint32_t g_need_n = 0, g_got_n = 0;
    // restart
    bool restart_pending = false;
    std::vector<uint8_t> restart_save;
    BlobIn restart_in;
    // the guest's own blobs
    BlobOut set_out;
    std::vector<uint8_t> start_bytes[MAX_SEATS];  // host: each guest's START
    BlobIn start_in;
    uint32_t end_code = END_NONE;
    // recording / replay
    FILE* rec = nullptr;
    std::vector<uint8_t> match_save;  // the save the match started from (the host's), for the recording
    FILE* play = nullptr;
    uint32_t play_version = 0;  // the recording's: from 3 a frame carries its facts' age
    bool replay_diff = false;
    FILE* lag = nullptr;  // MPNET_LAG: a line a frame, "frame asked_us played_us delay"

    ~State() {
        stop_inbox();
        for (auto& line : early) {
            std::fprintf(stderr, "[netplay] %s\n", line.c_str());  // it never had a seat: the lines go to stderr
        }
        if (log) std::fclose(log);
        if (rec) std::fclose(rec);
        if (play) std::fclose(play);
        if (lag) std::fclose(lag);
    }

    // ---- logging and files ----
    void say(const char* fmt, ...) {
        char text[2048];
        va_list ap;
        va_start(ap, fmt);
        std::vsnprintf(text, sizeof text, fmt, ap);
        va_end(ap);
        if (!log && !cfg.log_dir.empty() && seat >= 0 && seat < MAX_SEATS) {
            std::error_code ec;
            std::filesystem::create_directories(std::filesystem::path(cfg.log_dir), ec);
            std::string path = cfg.log_dir + "/netplay-seat" + std::to_string(seat) + ".txt";
            log = std::fopen(path.c_str(), cfg.again ? "a" : "w");  // a match started again goes on in the same log
        }
        FILE* to = log ? log : stderr;
        if (!log && !cfg.log_dir.empty()) {
            early.push_back(text);  // a guest before the host gives it its seat: the file is named by it
            return;
        }
        char who[24] = "[netplay]";  // a guest has no seat before the host gives it one
        if (seat >= 0 && seat < MAX_SEATS) std::snprintf(who, sizeof who, "[netplay seat %d]", seat);
        for (auto& line : early) {
            std::fprintf(to, "%s %s\n", who, line.c_str());
        }
        early.clear();
        std::fprintf(to, "%s %s\n", who, text);
        std::fflush(to);
    }

    void save_rdram(const uint8_t* mem, uint32_t frame, const char* why) {
        if (cfg.log_dir.empty()) {
            say("frame %u: RDRAM not saved (%s): no MPNET_LOG folder", frame, why);
            return;
        }
        std::string path =
            cfg.log_dir + "/autopsy-f" + std::to_string(frame) + "-seat" + std::to_string(seat) + ".bin";
        FILE* f = std::fopen(path.c_str(), "wb");
        if (!f) {
            return;
        }
        std::fwrite(mem, 1, game.rdram_size, f);
        std::fclose(f);
        say("frame %u: saved RDRAM (%s): %s", frame, why, path.c_str());
    }

    // The kept copy of frame f's RDRAM, or null.
    const uint8_t* snap_of(uint32_t f) const {
        if (snap_frame.empty() || snap_frame[f % snap_frame.size()] != f) {
            return nullptr;
        }
        return snaps.data() + static_cast<size_t>(f % snap_frame.size()) * game.rdram_size;
    }

    // ---- sending ----
    void head(Writer& w, uint8_t type) {
        w.u32(MAGIC);
        w.u8(VERSION);
        w.u8(type);
        w.u8(uint8_t(seat));
        w.u8(0);
        w.u64(cfg.key);
        w.u32(match_gen);
    }

    // The key a packet of this type to or from seat `to`'s copy carries (on a guest, `to` is 0: the host).
    // (a room that starts again gives a seat only to who has its secret: its HELLO and PONG carry it too)
    uint64_t key_for(uint8_t type, int to) const {
        return (type == HELLO || type == PONG) && !cfg.again ? cfg.key : cfg.key ^ peers[to].secret;
    }

    void send(int to, const Writer& w) {
        if (!w.over && peers[to].known && w.n >= KEY_AT + 8) {
            uint8_t out[MAX_PACKET];
            std::memcpy(out, w.buf, w.n);
            uint64_t key = key_for(w.buf[5], to);
            for (int i = 0; i < 8; i++) {
                out[KEY_AT + i] = uint8_t(key >> (8 * i));
            }
            sock.send_to(peers[to].addr, out, w.n);
        }
    }

    void send_blob(int to, BlobOut& b, int64_t now) {
        if (!b.active || b.done() || now - b.sent < 30) {
            return;
        }
        b.sent = now;
        uint32_t off = b.acked;
        for (uint32_t k = 0; k < BLOB_WINDOW; k++) {
            uint32_t len = std::min<uint32_t>(CHUNK, uint32_t(b.data.size()) - std::min<uint32_t>(off, uint32_t(b.data.size())));
            Writer w;
            head(w, BLOB);
            w.u8(b.id);
            w.u32(b.gen);
            w.u32(uint32_t(b.data.size()));
            w.u32(off);
            w.u16(uint16_t(len));
            if (len) {
                w.bytes(b.data.data() + off, len);
            }
            send(to, w);
            off += len;
            if (off >= b.data.size()) {
                break;
            }
        }
    }

    void ack_blob(int to, const BlobIn& b) {
        Writer w;
        head(w, BLOB_ACK);
        w.u8(b.id);
        w.u32(b.gen);
        w.u32(b.complete ? b.total : uint32_t(b.data.size()));
        w.u8(b.complete ? 1 : 0);
        send(to, w);
    }

    // A piece of a blob into b (in order only). True when it is complete now.
    bool take_blob(BlobIn& b, uint8_t id, uint32_t gen, uint32_t total, uint32_t off, const uint8_t* p, uint32_t len) {
        if (total > MAX_BLOB) {
            return false;
        }
        if (!b.started || b.gen != gen || b.id != id) {
            if (b.started && b.id == id && gen < b.gen) {
                return false;  // an older one
            }
            b = BlobIn{};
            b.id = id;
            b.gen = gen;
            b.started = true;
            b.total = total;
        }
        if (b.complete || total != b.total || off != b.data.size() || off + len > total) {
            return false;
        }
        b.data.insert(b.data.end(), p, p + len);
        if (b.data.size() == b.total) {
            b.complete = true;
            return true;
        }
        return false;
    }

    // ---- connecting ----
    bool open_socket() {
        if (sock.is_open()) {
            return true;
        }
        if (!sock.open(cfg.port)) {
            error = "can't open UDP port " + std::to_string(cfg.port);
            return false;
        }
        sock.seal(cfg.seal, punch_is_probe);
        return true;
    }

    void hold(bool on, int64_t& last) {
        if (!game.hold_screen) {
            return;
        }
        int64_t now = now_ms();
        if (!on || now - last >= HOLD_EVERY_MS) {
            last = now;
            game.hold_screen(on);
        }
    }

    bool host_connect() {
        host = true;
        seat = 0;
        seats = std::clamp(cfg.seats, 2, MAX_SEATS);
        if (!open_socket()) {
            return false;
        }
        say("hosting on port %u for %d players%s", sock.local_addr().port, seats, cfg.again ? ", again" : "");
        party_saved = cfg.go_on;
        match_gen = cfg.gen;
        for (int s = 1; cfg.again && s < seats; s++) {
            peers[s].known = cfg.seat_secret[s] != 0;
            peers[s].secret = cfg.seat_secret[s];
            peers[s].addr = cfg.seat_addr[s];
        }
        int64_t last_call = 0;
        mine = game.identity ? game.identity() : GameSet{};
        int64_t t0 = now_ms(), last_hold = 0;
        bool holding = false;
        bool start_made = false;
        while (true) {
            int64_t now = now_ms();
            receive();
            bool all = true;
            for (int s = 1; s < seats; s++) {
                all = all && peers[s].accepted;
            }
            if (all && !start_made) {
                start_made = true;
                make_start();
            }
            if (start_made) {
                bool done = true;
                for (int s = 1; s < seats; s++) {
                    if (!peers[s].start_out.active) {
                        // its copy closed once more and came back before it had the start: the same one again
                        if (peers[s].accepted) peers[s].start_out.start(BLOB_START, 1, start_bytes[s]);
                        done = false;
                        continue;
                    }
                    send_blob(s, peers[s].start_out, now);
                    done = done && peers[s].start_out.done();
                }
                if (done) {
                    break;
                }
            }
            uint32_t gone = 0;
            if (cfg.again) {
                bool call = now - last_call >= AGAIN_EVERY_MS;
                if (call) last_call = now;
                for (int s = 1; s < seats; s++) {
                    if (peers[s].boot && now - peers[s].heard < HOST_HEARD_MS) continue;
                    gone |= 1u << s;
                    if (call && !peers[s].boot && peers[s].addr.port) call_again(s);
                }
            }
            const int64_t limit = cfg.again ? int64_t(cfg.wait_ms) : int64_t(cfg.give_up_ms) * 3;
            const bool stopped = say_waiting(gone, t0, limit);
            const bool quits = game.quitting && game.quitting();
            if (stopped || quits || left_again || now - t0 > limit) {
                error = quits        ? "The game closed"
                        : left_again ? players(left_again) + " left the match"
                        : stopped    ? "You stopped waiting for " + players(gone)
                        : gone       ? players(gone) + " didn't come back in time"
                                     : "not every player connected in time";
                say("%s", error.c_str());
                for (int s = 1; cfg.again && s < seats; s++) {
                    Writer w;
                    head(w, BYE);
                    w.u8(END_TIMEOUT);
                    w.u8(uint8_t(left_again ? left_again : gone));
                    for (int k = 0; k < 3; k++) send(s, w);
                }
                if (holding) hold(false, last_hold);
                return false;
            }
            if (now - t0 > HOLD_AFTER_MS) {
                holding = true;
                hold(true, last_hold);
            }
            sock_wait(5);
        }
        if (holding) hold(false, last_hold);
        begin_match();
        return true;
    }

    // The host's START, the same for every guest but its seat: the delay, the ports, the options and the save.
    void make_start() {
        uint32_t worst = 0;
        for (int s = 1; s < seats; s++) {
            worst = std::max(worst, peers[s].ping);
        }
        stats.ping_ms = worst;
        first_delays();
        delay = want = start_delay;
        make_port_map();
        // The widest window in the room: no player's picture is wider than the one the game keeps its cameras and
        // stages for, so nobody sees past a map's edge.
        play_aspect = aspect_of(aspect_bits(game.window_aspect ? game.window_aspect() : 0.0f));
        for (int s = 1; s < seats; s++) {
            play_aspect = std::max(play_aspect, peers[s].aspect);
        }
        std::vector<uint8_t> save = game.save ? game.save() : std::vector<uint8_t>{};
        auto options = set_options(mine);
        if (game.apply_options && !options.empty()) {
            game.apply_options(options);  // the host plays by what it sends, whatever its player changes later
        }
        std::string each;
        for (int s = 0; s < seats; s++) {
            each += (s ? ", " : "") + std::to_string(want_delay[s]);
        }
        say("everyone is in: worst ping %u ms, input delay %u frames to start, then %s by seat; play aspect %.4f, "
            "save %zu bytes", worst, start_delay, each.c_str(), play_aspect, save.size());
        // every two guests' secret, for the PEERs between them (the head's comment)
        uint64_t pair[MAX_SEATS][MAX_SEATS] = {};
        for (int a = 1; a < seats; a++) {
            for (int b = a + 1; b < seats; b++) {
                while (!pair[a][b]) {
                    uint8_t r[8];
                    random_bytes(r, sizeof r);
                    std::memcpy(&pair[a][b], r, sizeof r);
                }
                pair[b][a] = pair[a][b];
            }
        }
        for (int s = 1; s < seats; s++) {
            std::vector<uint8_t> b;
            b.push_back(uint8_t(delay));
            b.push_back(uint8_t(seats));
            b.push_back(uint8_t(s));
            for (int p = 0; p < PORTS; p++) {
                b.push_back(pmap[p]);
            }
            for (int i = 0; i < 4; i++) {
                b.push_back(uint8_t(aspect_bits(play_aspect) >> (8 * i)));
            }
            b.push_back(uint8_t(options.size()));
            for (auto& [k, v] : options) {
                for (const std::string* t : {&k, &v}) {
                    size_t len = std::min<size_t>(t->size(), 255);
                    b.push_back(uint8_t(len));
                    b.insert(b.end(), t->begin(), t->begin() + len);
                }
            }
            uint32_t n = uint32_t(save.size());
            for (int i = 0; i < 4; i++) {
                b.push_back(uint8_t(n >> (8 * i)));
            }
            b.insert(b.end(), save.begin(), save.end());
            // the other guests: each one's seat, the address this copy hears it from, and the two's secret
            b.push_back(uint8_t(seats - 2));
            for (int k = 1; k < seats; k++) {
                if (k == s) continue;
                const Addr& a = peers[k].addr;
                b.push_back(uint8_t(k));
                put_addr(b, a);
                for (int i = 0; i < 8; i++) b.push_back(uint8_t(pair[s][k] >> (8 * i)));
            }
            b.push_back(party_saved ? 1 : 0);
            start_bytes[s] = b;
            peers[s].start_out.start(BLOB_START, 1, std::move(b));
        }
        match_save = save;
        if (game.use_save && game.save) {
            game.use_save(save);  // the host plays on online.bin too, so its own save is untouched by the match
        }
    }

    // The least delay a seat gets: its player's input delay setting (0, Auto: one frame).
    uint32_t floor_of(int s) const {
        uint32_t f = s == 0 ? uint32_t(std::max(cfg.delay, 0)) : peers[s].floor;
        return std::clamp<uint32_t>(f, 1, MAX_DELAY);
    }

    // Host: the delays to start from, from the pings (until the frames are timed). A seat's report must reach every
    // other copy by the frame it is for: the host's goes straight to each guest (half the guest's round trip), a
    // guest's straight to the host and to each other guest (PEER). The guests' own links aren't timed before the
    // start: two guests are taken to be as far apart as the farther of them is from the host. Farther, or a pair whose
    // link doesn't open (its reports come the long way, through the host), the first window's slack raises the delay.
    void first_delays() {
        period_us = game.frame_rate > 1 ? int64_t(1e6 / game.frame_rate) : 16667;
        int64_t way[MAX_SEATS] = {};
        for (int s = 1; s < seats; s++) {
            way[s] = int64_t(peers[s].ping) * 500;  // us, one way
        }
        start_delay = 1;
        for (int s = 0; s < seats; s++) {
            int64_t need = 0;
            for (int r = 1; r < seats; r++) {
                if (r == s) continue;
                need = std::max(need, s == 0 ? way[r] : std::max(way[s], way[r]));
            }
            if (s != 0 && seats == 2) need = way[s];
            uint32_t d = uint32_t((need + SLACK_MARGIN_US + period_us - 1) / period_us);
            want_delay[s] = std::clamp(std::max(d, floor_of(s)), 1u, MAX_DELAY);
            start_delay = std::max(start_delay, want_delay[s]);
        }
    }

    // Host: two guests with no straight link (a guest's INPUT said so) send each other their reports through the
    // host: each one's delay must cover its way to the host, the host's turn and the host's way on to the other. Raised
    // to that at once, from the pings (not a window at a time, half the delay again at most, from the slack: seconds
    // of hitches at the match's start); the slack lowers it if the way is shorter.
    void way_round(int a, int b) {
        int64_t P = std::max<int64_t>(period_us, 1);
        int64_t need = (int64_t(peers[a].ping) + peers[b].ping) * 500 + P;
        uint32_t d = std::clamp(uint32_t((need + SLACK_MARGIN_US + P - 1) / P), 1u, MAX_DELAY);
        say("seats %d and %d have no straight link: their reports go through the host", a, b);
        for (int r : {a, b}) {
            if (want_delay[r] < d) {
                say("frame %u: seat %d's input delay %u -> %u (the way through the host)", played, r, want_delay[r], d);
                want_delay[r] = d;
                changed_at[r] = played;
                windows[r] = 0;
            }
        }
    }

    uint32_t max_delay() const {
        uint32_t m = delay;
        for (int s = 0; s < seats; s++) m = std::max(m, want_delay[s]);
        return m;
    }

    void make_port_map() {
        for (int p = 0; p < PORTS; p++) {
            pmap[p] = p < seats ? uint8_t(p * 4 + 1) : 0;
        }
        if (cfg.port_map.empty()) {
            return;
        }
        int p = 0;
        size_t i = 0;
        std::string m = cfg.port_map + ",";
        while (p < PORTS && i < m.size()) {
            size_t comma = m.find(',', i);
            std::string one = m.substr(i, comma - i);
            int s = 0, c = 0;
            if (std::sscanf(one.c_str(), "%d.%d", &s, &c) == 2 && s >= 0 && s < seats && c >= 0 && c < PORTS) {
                pmap[p] = uint8_t(s * 4 + c + 1);
            } else {
                pmap[p] = 0;
            }
            p++;
            i = comma + 1;
        }
    }

    bool guest_connect() {
        host = false;
        if (!cfg.host.port) {
            error = "no host address";
            return false;
        }
        if (!open_socket()) {
            return false;
        }
        Peer& h = peers[0];
        h.known = true;
        h.addr = cfg.host;
        seat = cfg.want_seat > 0 && cfg.want_seat < MAX_SEATS ? cfg.want_seat : 0xFF;
        if (cfg.again) {
            h.secret = seat < MAX_SEATS ? cfg.seat_secret[seat] : 0;
            if (!h.secret) {
                error = "no seat to go back to";
                return false;
            }
        }
        while (!boot) {
            random_bytes(reinterpret_cast<uint8_t*>(&boot), sizeof boot);
        }
        say("joining %s", to_string(cfg.host).c_str());
        int64_t t0 = now_ms(), last_hold = 0, said = 0;
        bool holding = false;
        int stage = 0;  // 0 ping, 1 set sent and waiting for the verdict, 2 accepted: waiting for START
        mine = game.identity ? game.identity() : GameSet{};
        uint32_t ping = 0;
        while (!start_in.complete) {
            int64_t now = now_ms();
            receive();
            if (!error.empty()) {
                break;  // refused
            }
            if (stage == 0 && int(h.pongs.size()) >= HS_SAMPLES) {
                std::vector<int64_t> v = h.pongs;
                std::sort(v.begin(), v.end());
                ping = uint32_t(v[(v.size() * 9) / 10 - 1]);
                say("ping %u ms (90th percentile of %d); seat %d", ping, HS_SAMPLES, seat);
                set_out.start(BLOB_SET, 1, encode_set(mine));
                stage = 1;
            }
            if (stage == 1 && h.accepted) {
                stage = 2;
            }
            if (now - said >= 20) {
                said = now;
                Writer w;
                if (stage == 0) {
                    head(w, HELLO);
                    w.u32(uint32_t(now));
                    w.u32(boot);
                    send(0, w);
                } else {  // (accepted: still said, so that the host knows this copy is there)
                    head(w, JOIN);
                    w.u32(ping);
                    w.u8(uint8_t(std::clamp<int>(cfg.delay, 0, int(MAX_DELAY))));  // its least delay
                    w.u32(aspect_bits(game.window_aspect ? game.window_aspect() : 0.0f));
                    send(0, w);
                }
            }
            if (stage == 1) {
                send_blob(0, set_out, now);
            }
            // back into a match: the host may be waiting for somebody else, or for its own player to come back
            const int64_t since = cfg.again ? std::max(t0, h.heard) : t0;
            const int64_t limit = cfg.again ? int64_t(cfg.wait_ms) : int64_t(cfg.give_up_ms);
            if (now - since > limit || (cfg.again && now - t0 > 3 * limit)) {
                error = "no answer from the host at " + to_string(cfg.host);
                break;
            }
            if (cfg.again && now - since > HOST_HEARD_MS) {
                say_waiting(1u, since, limit);
            }
            if (game.quitting && game.quitting()) {
                error = "The game closed";
                Writer w;
                head(w, BYE);
                w.u8(END_LEFT);
                w.u8(0);
                for (int k = 0; k < 3 && cfg.again; k++) send(0, w);
                break;
            }
            if (now - t0 > HOLD_AFTER_MS) {
                holding = true;
                hold(true, last_hold);
            }
            sock_wait(5);
        }
        if (holding) hold(false, last_hold);
        if (!start_in.complete) {
            say("%s", error.c_str());
            return false;
        }
        // START: delay, seats, seat, ports, play aspect, options, save
        Reader r(start_in.data.data(), start_in.data.size());
        start_delay = r.u8();
        delay = want = start_delay;
        period_us = game.frame_rate > 1 ? int64_t(1e6 / game.frame_rate) : 16667;
        seats = r.u8();
        seat = r.u8();
        for (int p = 0; p < PORTS; p++) {
            pmap[p] = r.u8();
        }
        uint32_t aspect = r.u32();
        play_aspect = aspect_of(aspect);
        std::vector<std::pair<std::string, std::string>> options(r.u8());
        for (auto& [k, v] : options) {
            k = r.text();
            v = r.text();
        }
        uint32_t n = r.u32();
        const uint8_t* save = r.take(n);
        bool others_ok = take_others(r);
        party_saved = r.u8() != 0;
        bool ports_ok = true;
        for (int p = 0; p < PORTS; p++) {
            ports_ok = ports_ok && (pmap[p] == 0 || (pmap[p] - 1) / 4 < seats);  // a seat in the match
        }
        if (r.bad || delay < 1 || delay > MAX_DELAY || seats < 2 || seats > MAX_SEATS || seat < 1 || seat >= seats ||
            !ports_ok || !others_ok || (aspect != 0 && play_aspect == 0.0f)) {
            error = "the host's start makes no sense";
            say("%s", error.c_str());
            return false;
        }
        stats.ping_ms = ping;
        say("in: seat %d of %d, input delay %u frames to start, play aspect %.4f, %zu host options, save %u bytes",
            seat, seats, delay, play_aspect, options.size(), n);
        if (game.apply_options && !options.empty()) {
            game.apply_options(options);
        }
        match_save.assign(save, save + n);
        if (game.use_save && game.save) {
            game.use_save(match_save);
        }
        begin_match();
        return true;
    }

    // A guest's START: the other guests (seat, address, the pair's secret). Each is a peer from now on, whose PEERs
    // are believed with that secret alone. An address the host gives that no guest should send to (none, a broadcast
    // or multicast one, or this machine's own unless the host is on it) is kept unsent to: that guest's link opens only
    // from its side (its PEERs say where it is). Config::peer_via stands in for an address (where the
    // room heard that guest, or the harness's links).
    bool take_others(Reader& r) {
        uint8_t count = r.u8();
        if (r.bad || seats < 2 || seats > MAX_SEATS || count != seats - 2) {
            return false;
        }
        for (uint8_t i = 0; i < count; i++) {
            int k = r.u8();
            Addr a = read_addr(r);
            uint64_t secret = r.u64();
            if (r.bad || k < 1 || k >= seats || k == seat || peers[k].known || !secret) {
                return false;
            }
            bool ok = sendable(a, cfg.host.loopback());
            if (cfg.peer_via[k].set()) {
                a = cfg.peer_via[k];
                ok = true;
            }
            Peer& p = peers[k];
            p.known = true;
            p.secret = secret;
            p.addr = ok ? a : Addr{};
            p.link_to = ok;
            p.link_heard = p.link_sent = 0;
            say("seat %d's player: a straight link to %s", k, ok ? to_string(a).c_str() : "(no address to send to)");
        }
        return true;
    }

    void begin_match() {
        started = true;
        reset_lockstep();
        sync_relay();
        start_inbox();
        if (!cfg.lag_log.empty() && !lag) {
            lag = std::fopen(cfg.lag_log.c_str(), "w");
            if (lag) {
                std::fprintf(lag, "# netplay lag: seat %d of %d; frame, asked and played (steady clock, us), delay\n",
                             seat, seats);
            }
        }
        if (!cfg.record.empty() && !rec) {
            // a match started again is a recording of its own: "<name>.<generation>", the same on every copy
            const std::string name = cfg.record + (match_gen ? "." + std::to_string(match_gen) : "");
            rec = std::fopen(name.c_str(), "wb");
            if (rec) {
                Writer w;
                w.u32(0x524E504Du);  // "MPNR"
                w.u32(3);
                w.u32(uint32_t(seat));
                w.u32(uint32_t(seats));
                w.u32(start_delay);
                w.u32(aspect_bits(play_aspect));  // since version 2
                w.text(game.id);
                std::fwrite(w.buf, 1, w.n, rec);
                // The save the match started from, beside it: a replay of a real game starts from it too.
                if (FILE* f = match_save.empty() ? nullptr : std::fopen((name + ".save").c_str(), "wb")) {
                    std::fwrite(match_save.data(), 1, match_save.size(), f);
                    std::fclose(f);
                }
            }
        }
    }

    void reset_lockstep() {
        played = 0;
        agreed.clear();
        agreed_upto = 0;
        // every seat's first start_delay frames are start reports: every fact set, no pads (frames the same
        // everywhere before anyone's first report)
        Inputs start;
        start.facts = 0xFFFFFFFFu;
        int64_t now = now_us();
        for (Reports& r : reps) {
            r.reset(start_delay, start, now);
        }
        delay = want = start_delay;
        rep_acked = start_delay;
        my_dig.clear();
        dig_made = dig_acked = 0;
        sent_rep = sent_dig = 0;
        ask_us = prev_ask_us = 0;
        gaps.clear();
        last_slack_known = false;
        std::fill(std::begin(win_slack), std::end(win_slack), NO_SLACK);
        pace_left_us = pace_now_us = 0;
        host_pos_known = false;
        for (int s = 0; s < MAX_SEATS; s++) {
            changed_at[s] = 0;
            windows[s] = 0;
        }
        for (Peer& p : peers) {
            std::fill(std::begin(p.have), std::end(p.have), start_delay);
            std::fill(std::begin(p.sent_upto), std::end(p.sent_upto), start_delay);
            p.slack_known = false;
            p.lead_in = p.lead_in_last = p.lead_out = NO_LEAD;
            p.dig.clear();
            p.dig_upto = 0;
            p.cmp_next = 0;
            p.same_upto = 0;
            p.gaps_out.clear();
            p.rs_tries = 0;
            p.rs_last = 0;
            p.said_desync = false;
            p.heard = now_ms();
        }
        rs_seat = -1;
        rs_at = 0;
        rs_have = false;
        g_rs_at = 0;
        gaps_out.clear();
        place_log.clear();
        dump_req = 0;
        dumped = false;
        restart_pending = false;
    }

    // ---- receiving ----
    // From the match's start on, a thread takes the packets off the socket and stamps when each came.
    void start_inbox() {
        if (in_on || !sock.is_open()) {
            return;
        }
        in_on = true;
        in_stop = false;
        in_thread = std::thread([this] {
            uint8_t buf[MAX_PACKET + 64];
            while (!in_stop.load()) {
                Addr from;
                int n = sock.recv_from(buf, sizeof buf, from, 20);
                bye_if_quitting();
                if (n > 0) {
                    int64_t at = now_us();
                    if (drop && drop(sock, buf, size_t(n))) {
                        continue;
                    }
                    Reader head(buf, size_t(n));
                    if (head.u32() != MAGIC || head.u8() != VERSION) {
                        continue;  // not the match's: nothing to keep it for
                    }
                    if (host) {
                        relay(buf, size_t(n), from);
                        say_over(buf, size_t(n), from);
                    }
                    Datagram d{std::vector<uint8_t>(buf, buf + n), from, at};
                    {
                        std::lock_guard<std::mutex> lock(in_mu);
                        if (inbox.size() >= MAX_INBOX) {
                            continue;  // the frame's thread is stopped (a game that hangs); a flood can't grow it
                        }
                        inbox.push_back(std::move(d));
                    }
                    in_cv.notify_one();
                } else if (n < 0) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
            }
        });
    }

    void stop_inbox() {
        if (in_on) {
            in_stop = true;
            in_thread.join();
            in_on = false;
        }
    }

    // On the receiving thread. This program closes in the middle of the match, because its player wants it to: the
    // others hear it now, and don't wait for a copy that isn't coming back.
    void bye_if_quitting() {
        if (!game.quitting || said_bye || !game.quitting()) {
            return;
        }
        said_bye = true;
        std::lock_guard<std::mutex> lock(fwd_mu);
        if (fwd_over) {
            return;
        }
        for (int k = 0; k < 3; k++) {
            for (int s = 0; s < MAX_SEATS; s++) {
                if (fwd_known[s]) send_bye(fwd_addr[s], fwd_secret[s]);
            }
        }
    }

    // The host's, on the receiving thread: somebody comes back to a match that has ended meanwhile.
    void say_over(const uint8_t* data, size_t size, const Addr& from) {
        Reader r(data, size);
        if (r.u32() != MAGIC || r.u8() != VERSION || r.u8() != HELLO) {
            return;
        }
        int s = r.u8();
        r.u8();
        uint64_t key = r.u64();
        std::lock_guard<std::mutex> lock(fwd_mu);
        if (!r.bad && fwd_over && s >= 1 && s < MAX_SEATS && fwd_known[s] && key == (cfg.key ^ fwd_secret[s])) {
            send_bye(from, fwd_secret[s]);
        }
    }

    void send_bye(const Addr& to, uint64_t secret) {
        Writer w;
        w.u32(MAGIC);
        w.u8(VERSION);
        w.u8(BYE);
        w.u8(uint8_t(seat));
        w.u8(0);
        w.u64(cfg.key ^ secret);
        w.u32(fwd_gen);
        w.u8(END_LEFT);
        w.u8(0);
        sock.send_to(to, w.buf, w.n);
    }

    // The host's relay, on the receiving thread: a guest's INPUT of this match, from the address the seat plays from,
    // has its reports (the list INPUT starts with) passed on to every other guest as a RELAY, at once. The frame's
    // thread handles the INPUT as ever (and FRAME carries the reports again).
    void relay(const uint8_t* data, size_t size, const Addr& from) {
        Reader r(data, size);
        if (r.u32() != MAGIC || r.u8() != VERSION || r.u8() != INPUT) {
            return;
        }
        int s = r.u8();
        r.u8();
        uint64_t key = r.u64();
        uint32_t gen = r.u32();
        size_t list_at = r.at;
        read_reports(r, nullptr, 0);
        if (r.bad || s < 1 || s >= MAX_SEATS) {
            return;
        }
        std::lock_guard<std::mutex> lock(fwd_mu);
        if (!fwd_on || gen != fwd_gen || !fwd_known[s] || fwd_addr[s] != from || key != (cfg.key ^ fwd_secret[s])) {
            return;
        }
        Writer w;
        w.u32(MAGIC);
        w.u8(VERSION);
        w.u8(RELAY);
        w.u8(0);
        w.u8(0);
        w.u64(cfg.key);
        w.u32(gen);
        w.u8(uint8_t(s));
        w.bytes(data + list_at, r.at - list_at);
        if (w.over) {
            return;
        }
        for (int k = 1; k < MAX_SEATS; k++) {
            if (k != s && fwd_known[k]) {
                uint64_t to_key = cfg.key ^ fwd_secret[k];  // the seat it goes to's
                for (int i = 0; i < 8; i++) {
                    w.buf[KEY_AT + i] = uint8_t(to_key >> (8 * i));
                }
                sock.send_to(fwd_addr[k], w.buf, w.n);
            }
        }
    }

    // The frame's thread tells the relay where the guests are now.
    void sync_relay() {
        std::lock_guard<std::mutex> lock(fwd_mu);
        fwd_on = host && started && !ended && seats > 2;
        fwd_over = ended && !starts_again;
        fwd_gen = match_gen;
        for (int s = 0; s < MAX_SEATS; s++) {
            fwd_known[s] = (host ? s > 0 && s < seats : s == 0) && peers[s].known;
            if (fwd_known[s]) {
                fwd_addr[s] = peers[s].addr;
                fwd_secret[s] = peers[s].secret;
            }
        }
    }

    // Waits up to ms for a packet (handling it and any others at once).
    void sock_wait(int ms) {
        if (in_on) {
            {
                std::unique_lock<std::mutex> lock(in_mu);
                in_cv.wait_for(lock, std::chrono::milliseconds(ms), [&] { return !inbox.empty(); });
            }
            receive();
            return;
        }
        uint8_t buf[MAX_PACKET + 64];
        Addr from;
        int n = sock.recv_from(buf, sizeof buf, from, ms);
        if (n > 0) {
            cur_at = now_us();
            handle(buf, size_t(n), from);
        }
    }

    void receive() {
        if (in_on) {
            std::deque<Datagram> got;
            {
                std::lock_guard<std::mutex> lock(in_mu);
                got.swap(inbox);
            }
            for (Datagram& d : got) {
                cur_at = d.at;
                cur_checked = true;
                handle(d.bytes.data(), d.bytes.size(), d.from);
            }
            cur_checked = false;
            sync_relay();
            return;
        }
        uint8_t buf[MAX_PACKET + 64];
        for (int k = 0; k < 1000; k++) {
            Addr from;
            int n = sock.recv_from(buf, sizeof buf, from, 0);
            if (n <= 0) {
                break;
            }
            cur_at = now_us();
            handle(buf, size_t(n), from);
        }
    }

    // This copy's frame position at time `at` (us), in thousandths of a frame: the frame asked for last, and how far
    // into its frame time; a frame that waits stays just short of the next.
    uint32_t pos_at(int64_t at) const {
        int64_t base = int64_t(ask_t) * 1000, since = at - ask_us;
        if (at < ask_us && prev_ask_us) {
            base -= 1000;
            since = at - prev_ask_us;
        }
        int64_t part = period_us > 0 ? since * 1000 / period_us : 0;
        return uint32_t(base + std::clamp<int64_t>(part, 0, 999));
    }

    // A packet's lead: how far ahead this copy was when it came of where the sender was when it left.
    static void take_lead(Peer& p, int32_t lead) {
        p.lead_in = p.lead_in == NO_LEAD ? lead : std::min(p.lead_in, lead);
    }

    void handle(const uint8_t* data, size_t size, Addr from) {
        if (!cur_checked && drop && drop(sock, data, size)) {
            return;
        }
        Reader r(data, size);
        if (r.u32() != MAGIC || r.u8() != VERSION) {
            return;
        }
        uint8_t type = r.u8();
        int from_seat = r.u8();
        r.u8();
        uint64_t key = r.u64();
        uint32_t gen = r.u32();
        if (r.bad) {
            return;
        }
        // HELLO and PONG carry the room's key; the rest the room's key and the seat's secret (the head's comment). A
        // HELLO goes only to the host and a PONG only to a guest: the other way, one with the room's key alone would pass
        // as a seat's packet, and move that seat (or the host) to its sender's address.
        if (type == (host ? PONG : HELLO)) {
            return;
        }
        // a PEER comes from another guest, straight: never to the host, and only from a seat in this match
        if (type == PEER && (host || from_seat < 1 || from_seat >= seats || from_seat == seat)) {
            return;
        }
        int of = host || type == PEER ? from_seat : 0;
        cur_seat_key = of >= 0 && of < MAX_SEATS && peers[of].known && peers[of].secret &&
                       key == (cfg.key ^ peers[of].secret);
        bool open = (type == HELLO || type == PONG) && !cfg.again;
        if (!cur_seat_key && !(open && key == cfg.key)) {
            return;
        }
        if (host) {
            host_handle(r, type, from_seat, gen, from);
        } else if (type == PEER) {
            guest_peer(r, from_seat, gen, from);
        } else {
            guest_handle(r, type, from_seat, gen, from);
        }
    }

    // Another guest's PEER (its seat and key checked): how far it has this copy's reports, and its own. Its address is
    // where the last one came from (a router may give it another port; only that pair's secret speaks for it).
    void guest_peer(Reader& r, int k, uint32_t gen, Addr from) {
        if (gen != match_gen || !started || ended) {
            return;
        }
        uint32_t have = r.u32();
        Reader past = r;
        read_reports(past, nullptr, 0);
        if (past.bad) {
            return;
        }
        read_reports(r, &reps[k], cur_at);
        Peer& p = peers[k];
        const int64_t now = now_ms();
        // Two guests may reach each other in two ways (IPv4 and IPv6) and start on one each. The one with the lower
        // seat stays on its own while it is heard there, and the other follows, or they would swap for ever.
        const bool stay = seat < k && p.link_to && from != p.addr && p.addr_heard && now - p.addr_heard < LINK_LIVE_MS;
        if (!stay) p.addr_heard = now;
        if (!stay && (!p.link_heard || !p.link_to || from != p.addr)) {
            say("seat %d's player: linked straight, at %s", k, to_string(from).c_str());
            p.addr = from;
            p.link_to = true;
        }
        stats.linked |= 1u << k;
        p.link_heard = now;
        p.have[seat] = std::max(p.have[seat], std::min(have, reps[seat].upto));
    }

    // The seat a HELLO from this address gets (-1: none free).
    int seat_for(Addr from, int want) {
        for (int s = 1; s < seats; s++) {
            if (peers[s].known && peers[s].addr == from) {
                return s;
            }
        }
        // a seat the room gave to an address is that address's alone; an address with a seat of its own gets no other
        for (int s = 1; s < seats; s++) {
            if (cfg.seat_addr[s].set() && cfg.seat_addr[s] == from) {
                return s;
            }
        }
        auto free = [&](int s) { return !cfg.seat_addr[s].set() && (!peers[s].known || peers[s].refused); };
        if (want >= 1 && want < seats && free(want)) {
            return want;
        }
        for (int s = 1; s < seats; s++) {
            if (free(s)) {
                return s;
            }
        }
        return -1;
    }

    void host_handle(Reader& r, uint8_t type, int s, uint32_t gen, Addr from) {
        int64_t now = now_ms();
        if (type == HELLO) {
            uint32_t t = r.u32();
            uint32_t boot_no = r.u32();
            if (r.bad) {
                return;
            }
            if (started) {
                // A new copy that has a seat's secret: its player's game closed, and they are back.
                if (cur_seat_key && s >= 1 && s < seats && boot_no && boot_no != peers[s].boot) {
                    say("player %d is back, at %s", s + 1, to_string(from).c_str());
                    peers[s].addr = from;
                    start_again(s);
                }
                return;
            }
            if (cur_seat_key && !cfg.again) {
                return;
            }
            int got = cfg.again ? s : seat_for(from, s);
            if (got < 1 || got >= seats) {
                return;
            }
            Peer& p = peers[got];
            if (cfg.again ? p.boot != boot_no : !p.known || p.addr != from) {
                const uint64_t had = cfg.again ? p.secret : 0;
                p = Peer{};
                p.known = true;
                p.addr = from;
                p.boot = boot_no;
                p.secret = had;
                while (!p.secret) {
                    uint8_t b[8];
                    random_bytes(b, sizeof b);
                    std::memcpy(&p.secret, b, sizeof b);
                }
                say("player at %s takes seat %d", to_string(from).c_str(), got);
            }
            p.addr = from;
            p.heard = now;
            Writer w;
            head(w, PONG);
            w.u32(t);
            w.u8(uint8_t(got));
            w.u8(uint8_t(seats));
            w.u64(p.secret);  // to this address alone: from now on its packets carry it
            send(got, w);
            return;
        }
        if (s < 1 || s >= seats || !peers[s].known) {
            return;
        }
        Peer& p = peers[s];
        if (p.addr != from) {
            // A router can give a player a new port in the middle of a match: its packets carry its seat's secret.
            say("seat %d now at %s (was %s)", s, to_string(from).c_str(), to_string(p.addr).c_str());
            p.addr = from;
        }
        p.heard = now;
        switch (type) {
            case BLOB: {
                uint8_t id = r.u8();
                uint32_t bgen = r.u32(), total = r.u32(), off = r.u32();
                uint16_t len = r.u16();
                const uint8_t* q = r.take(len);
                if (!r.bad && id == BLOB_SET && !started) {
                    take_blob(p.set_in, id, bgen, total, off, q, len);
                    ack_blob(s, p.set_in);
                }
                break;
            }
            case BLOB_ACK: {
                uint8_t id = r.u8();
                uint32_t bgen = r.u32(), upto = r.u32();
                for (BlobOut* b : {&p.start_out, &p.restart_out}) {
                    if (!r.bad && b->active && b->id == id && b->gen == bgen && upto >= b->acked) {
                        b->acked = std::min<uint32_t>(upto, uint32_t(b->data.size()));
                        b->got_ack = true;
                        b->sent = 0;  // on with the next window
                    }
                }
                break;
            }
            case JOIN: {
                uint32_t ping = r.u32();
                uint8_t floor = r.u8();
                uint32_t aspect = r.u32();
                if (r.bad || started) {
                    break;
                }
                p.ping = ping;
                p.floor = floor;
                p.ping_known = true;
                p.aspect = aspect_of(aspect);
                if (p.set_in.complete && !p.accepted && !p.refused) {
                    GameSet theirs;
                    if (!decode_set(p.set_in.data.data(), p.set_in.data.size(), theirs)) {
                        p.refusal = {"Player " + std::to_string(s + 1) + "'s game check is unreadable"};
                    } else {
                        p.refusal = set_differences(mine, theirs, false, s + 1);
                    }
                    if (p.refusal.empty()) {
                        p.accepted = true;
                        say("seat %d: same game, ping %u ms", s, ping);
                    } else {
                        p.refused = true;
                        refusal = p.refusal;
                        for (auto& l : p.refusal) {
                            say("seat %d refused: %s", s, l.c_str());
                        }
                    }
                }
                if (p.accepted || p.refused) {
                    // VERDICT: accepted, or the lines written for the guest
                    Writer w;
                    head(w, VERDICT);
                    w.u8(p.accepted ? 1 : 0);
                    if (p.refused) {
                        GameSet theirs;
                        decode_set(p.set_in.data.data(), p.set_in.data.size(), theirs);
                        auto lines = set_differences(mine, theirs, true, s + 1);
                        size_t n = 0;
                        for (auto& l : lines) {
                            if (w.room() < l.size() + 8) break;
                            n++;
                        }
                        w.u8(uint8_t(n));
                        for (size_t i = 0; i < n; i++) w.text(lines[i]);
                    }
                    send(s, w);
                }
                break;
            }
            case INPUT:
                if (gen == match_gen && started) {
                    host_input(r, s);
                }
                break;
            case RSYNC:
                if (gen == match_gen && started) {
                    host_rsync(r, s);
                }
                break;
            case BYE:
                if (started && !ended) {
                    end_match(END_LEFT, players(1u << s) + " left the match", 1u << s);
                } else if (!started && cfg.again) {
                    left_again |= 1u << s;
                }
                break;
        }
    }

    void host_input(Reader& r, int s) {
        Peer& p = peers[s];
        read_reports(r, &reps[s], cur_at);  // first: the relay passes this part on as it is
        uint8_t nhave = r.u8();
        for (uint8_t i = 0; i < nhave && !r.bad; i++) {
            uint8_t of = r.u8();
            uint32_t have = r.u32();
            if (!r.bad && of < seats && of != s) {
                p.have[of] = std::max(p.have[of], std::min(have, reps[of].upto));
            }
        }
        uint32_t dfirst = r.u32();
        uint8_t dn = r.u8();
        for (uint32_t i = 0; i < dn && !r.bad; i++) {
            uint64_t sum = r.u64();
            uint32_t f = dfirst + i;
            if (!r.bad && f >= p.dig_upto && f < p.dig_upto + RING) {
                p.dig.put(f, sum);
            }
        }
        while (p.dig.has(p.dig_upto)) {
            p.dig_upto++;
        }
        uint32_t rs_done = r.u32();
        uint8_t rs_ok = r.u8();
        uint32_t rs_bytes = r.u32();
        uint32_t rs_missed = r.u32();
        uint32_t their_pos = r.u32();
        int32_t lead_out = int32_t(r.u32());
        uint32_t slack_end = r.u32();
        uint8_t slack_known = r.u8();
        int32_t slack[MAX_SEATS];
        for (int k = 0; k < seats; k++) {
            slack[k] = int32_t(r.u32());
        }
        uint8_t unlinked = r.u8();
        if (r.bad) {
            return;
        }
        for (int k = 1; k < seats; k++) {
            if (k != s && unlinked >> k & 1 && !via_host[s][k]) {
                via_host[s][k] = via_host[k][s] = true;
                way_round(s, k);
            }
        }
        take_lead(p, pos_diff(pos_at(cur_at), their_pos));
        p.lead_out = lead_out;
        if (slack_known && (!p.slack_known || int32_t(slack_end - p.slack_end) > 0)) {
            p.slack_known = true;
            p.slack_end = slack_end;
            std::copy(slack, slack + seats, p.slack);
        }
        if (rs_seat == s && rs_done == rs_seq && rs_seq) {
            stats.repair_bytes += rs_bytes;
            if (rs_ok) {
                stats.repairs_ok++;
                p.gaps_out.push_back({rs_from, rs_at});
                say("seat %d repaired at frame %u (%u bytes); the next frames must match", s, rs_at, rs_bytes);
            } else {
                say("seat %d: the repair at frame %u didn't take", s, rs_at);
            }
            rs_seat = -1;
            rs_have = false;
            if (!rs_ok) {
                host_restart("a repair didn't take");
            }
        } else if (rs_seat == s && rs_missed == rs_seq && rs_seq) {
            say("seat %d was past frame %u when it heard of the repair: again, later", s, rs_at);
            rs_seat = -1;
            rs_have = false;
            p.rs_tries--;
            p.rs_last = 0;
            start_repair(s);
        }
    }

    void guest_handle(Reader& r, uint8_t type, int s, uint32_t gen, Addr from) {
        if (s != 0) {
            return;
        }
        Peer& h = peers[0];
        if (type == PONG) {
            // the room's key only: believed from the address it asked alone, and it moves nothing
            uint32_t t = r.u32();
            uint8_t got = r.u8();
            uint8_t n = r.u8();
            uint64_t secret = r.u64();
            if (r.bad || started || (from != h.addr && !cfg.again) || got < 1 || got >= MAX_SEATS || n < 2 || n > MAX_SEATS ||
                got >= n || !secret) {
                return;
            }
            h.addr = from;
            h.heard = now_ms();
            seat = got;
            seats = n;
            match_gen = gen;
            h.secret = secret;
            if (h.pongs.size() < size_t(HS_SAMPLES)) {
                // The HELLOs sent before the host's first answer waited in its socket while its game started: their
                // round trips are mostly that wait (344 ms on an 8 ms link, so 11 frames of delay for a match's first
                // ten seconds). Only the ones sent after it are the network's.
                uint32_t now = uint32_t(now_ms());
                if (!h.answered) {
                    h.answered = true;
                    h.answered_at = now;
                } else if (int32_t(t - h.answered_at) >= 0) {
                    h.pongs.push_back(std::max<int64_t>(0, int64_t(now - t)));
                }
            }
            return;
        }
        if (from != h.addr) {
            // the host's router gave it a new port: its packets carry this seat's secret
            say("the host is now at %s (was %s)", to_string(from).c_str(), to_string(h.addr).c_str());
            h.addr = from;
        }
        h.heard = now_ms();
        switch (type) {
            case VERDICT: {
                uint8_t ok = r.u8();
                if (r.bad || started) {
                    break;
                }
                if (ok) {
                    h.accepted = true;
                } else {
                    refusal.clear();
                    uint8_t n = r.u8();
                    for (uint8_t i = 0; i < n && !r.bad; i++) {
                        refusal.push_back(r.text());
                    }
                    error = "The host refused to start: your game differs from the host's.";
                    std::string text;
                    for (auto& l : refusal) {
                        say("refused: %s", l.c_str());
                        text += "\n" + l;
                    }
                    if (game.show_message) {
                        game.show_message("Can't join", error + text);
                    }
                }
                break;
            }
            case BLOB: {
                uint8_t id = r.u8();
                uint32_t bgen = r.u32(), total = r.u32(), off = r.u32();
                uint16_t len = r.u16();
                const uint8_t* q = r.take(len);
                if (r.bad) {
                    break;
                }
                if (id == BLOB_START) {
                    take_blob(start_in, id, bgen, total, off, q, len);
                    ack_blob(0, start_in);
                } else if (id == BLOB_RESTART && started) {
                    if (bgen <= match_gen) {
                        // one we have taken up: say so again
                        BlobIn done;
                        done.id = id;
                        done.gen = bgen;
                        done.complete = true;
                        done.total = total;
                        ack_blob(0, done);
                    } else {
                        take_blob(restart_in, id, bgen, total, off, q, len);
                        ack_blob(0, restart_in);
                        restart_pending = true;
                    }
                }
                break;
            }
            case BLOB_ACK: {
                uint8_t id = r.u8();
                uint32_t bgen = r.u32(), upto = r.u32();
                if (!r.bad && set_out.active && id == set_out.id && bgen == set_out.gen && upto >= set_out.acked) {
                    set_out.acked = std::min<uint32_t>(upto, uint32_t(set_out.data.size()));
                    set_out.got_ack = true;
                    set_out.sent = 0;
                }
                break;
            }
            case FRAME:
                if (gen == match_gen && started) {
                    guest_frame(r);
                }
                break;
            case RELAY:
                if (gen == match_gen && started) {
                    uint8_t of = r.u8();
                    if (!r.bad && of > 0 && of < seats && of != seat) {
                        read_reports(r, &reps[of], cur_at);
                    }
                }
                break;
            case RSYNC:
                if (gen == match_gen && started) {
                    guest_rsync(r);
                }
                break;
            case AGAIN:
                if (started && !ended && gen > match_gen) {
                    say("the match starts again");
                    ended = starts_again = true;
                    again_gen = gen;
                }
                break;
            case BYE:
                if (!started && cfg.again && error.empty()) {
                    error = "The host ended the match";
                }
                if (started && !ended) {
                    uint8_t code = r.u8();
                    uint32_t who = r.u8() & ((1u << seats) - 1) & ~(1u << seat);  // not this copy: then it's the host's end
                    if (r.bad) who = 0;
                    end_match(code == END_DESYNC ? END_DESYNC : END_LEFT,
                              code == END_DESYNC ? "The game went out of step and couldn't be repaired"
                              : !who             ? "The host ended the match"
                                     : players(who) + (code == END_TIMEOUT ? " stopped answering" : " left the match"));
                }
                break;
        }
    }

    void guest_frame(Reader& r) {
        Peer& h = peers[0];
        uint32_t rep_have = r.u32();
        uint32_t dig_have = r.u32();
        uint8_t want_now = r.u8();
        uint32_t their_pos = r.u32();
        int32_t lead_out = int32_t(r.u32());
        uint32_t dump = r.u32();
        uint32_t seq = r.u32(), rs_at_frame = r.u32(), rs_from_frame = r.u32();
        uint8_t ended_code = r.u8();
        uint8_t lists = r.u8();
        for (uint8_t i = 0; i < lists && !r.bad; i++) {
            uint8_t of = r.u8();
            read_reports(r, of < seats && of != seat ? &reps[of] : nullptr, cur_at);
        }
        if (r.bad) {
            return;
        }
        rep_acked = std::max(rep_acked, std::min(rep_have, reps[seat].upto));
        dig_acked = std::max(dig_acked, std::min(dig_have, dig_made));
        if (!host_pos_known || pos_diff(their_pos, host_pos_seen) >= 0) {
            host_pos_known = true;  // the newest FRAME says the delay and the lead (one reordered could be older)
            host_pos_seen = their_pos;
            want = std::clamp<uint32_t>(want_now, 1, MAX_DELAY);
            h.lead_out = lead_out;
        }
        take_lead(h, pos_diff(pos_at(cur_at), their_pos));
        if (dump && !dump_req) {
            dump_req = dump;
        }
        if (seq && seq > g_rs_seq) {
            g_rs_seq = seq;
            if (played > rs_at_frame) {
                g_rs_missed = seq;  // past it already: the host picks another
            } else {
                g_rs_at = rs_at_frame;
                g_rs_from = rs_from_frame;
                g_diff_known = false;
            }
        }
        if (ended_code != END_NONE && !ended) {
            end_match(ended_code, ended_code == END_DESYNC ? "The game went out of step and couldn't be repaired"
                                                           : "The host ended the match");
        }
    }

    // ---- the lockstep ----
    // Every copy: each frame whose reports are all in, made the same way everywhere: pads by the port map, facts
    // OR'd. (The start reports make the frames before anyone's first report: every fact set, no pads.)
    void make_frames() {
        while (agreed_upto < played + RING / 2) {
            uint32_t f = agreed_upto;
            for (int s = 0; s < seats; s++) {
                if (reps[s].upto <= f) {
                    return;
                }
            }
            Inputs a;
            for (int s = 0; s < seats; s++) {
                a.facts |= reps[s].get(f).facts;
                a.age = std::max(a.age, reps[s].get(f).age);
            }
            for (int p = 0; p < PORTS; p++) {
                if (!pmap[p]) {
                    a.err[p] = NO_CONTROLLER;
                    continue;
                }
                const Inputs& from = reps[(pmap[p] - 1) / 4].get(f);
                int c = (pmap[p] - 1) % 4;
                for (int k = 0; k < READS; k++) {
                    a.pads[p][k] = from.pads[c][k];
                }
                a.err[p] = from.err[c];
            }
            agreed.put(f, a);
            agreed_upto = f + 1;
        }
    }

    // Host: each guest's fingerprints against its own, frame by frame.
    void host_compare() {
        const Peer& me = peers[0];
        for (int s = 1; s < seats; s++) {
            Peer& p = peers[s];
            while (p.cmp_next < me.dig_upto && p.cmp_next < p.dig_upto) {
                uint32_t f = p.cmp_next++;
                if (!me.dig.has(f) || !p.dig.has(f)) {
                    continue;  // (fell out of the ring: can't happen in step)
                }
                if (me.dig.get(f) != p.dig.get(f)) {
                    mismatch(s, f);
                    continue;
                }
                p.same_upto = f + 1;
                if (p.rs_tries && rs_seat != s && f > p.rs_last + RS_CHECK) {
                    say("seat %d: the repair at frame %u held for %u frames", s, p.rs_last, RS_CHECK);
                    p.rs_tries = 0;  // a later difference is a new one, with three tries of its own
                }
            }
        }
    }

    void mismatch(int s, uint32_t f) {
        Peer& p = peers[s];
        stats.mismatches++;
        stats.first_difference = std::min(stats.first_difference, f);
        if (!p.said_desync || stats.mismatches <= 20 || stats.mismatches % 300 == 0) {
            say("frame %u: DIFFERENT: seat %d's fingerprint differs from the host's", f, s);
            p.said_desync = true;
        }
        if (!dump_req) {
            dump_req = f + 1;  // the first difference: every copy saves its memory (frame() does)
        }
        if (f <= p.rs_last || rs_seat >= 0 || restart_pending || ended) {
            return;  // a repair is on its way for it, or another seat's is running
        }
        if (!cfg.repair || p.rs_tries >= RS_TRIES) {
            host_restart(cfg.repair ? "three repairs didn't hold" : "repair is off");
            return;
        }
        start_repair(s);
    }

    void start_repair(int s) {
        Peer& p = peers[s];
        p.rs_tries++;
        stats.repairs++;
        rs_seq++;
        rs_seat = s;
        // a frame the guest can't have played yet: it can be at most a delay past the frames made here
        rs_at = agreed_upto + std::min<uint32_t>(2 * max_delay() + 6, 120) + 15;
        p.rs_last = rs_at;
        rs_from = p.same_upto;
        rs_have = false;
        rs_same_calls = false;
        rs_ndiff = -1;
        rs_their_got = 0;
        rs_their.assign(rs_areas(), 0);
        say("seat %d: repair %u (try %u of %u) at frame %u", s, rs_seq, p.rs_tries, RS_TRIES, rs_at);
    }

    void host_restart(const std::string& why) {
        if (restart_pending || ended) {
            return;
        }
        if (!game.restart && party_saved && cfg.returns < MAX_RETURNS) {
            say("%s: everyone starts the match again from the last turn's save", why.c_str());
            start_again(0);
            return;
        }
        std::vector<uint8_t> save = game.turn_save ? game.turn_save() : std::vector<uint8_t>{};
        if (!game.restart || save.empty() || stats.restarts >= MAX_RESTARTS) {
            say("%s, and %s: the match ends", why.c_str(),
                !game.restart ? "the game can't restart" : save.empty() ? "there is no turn save yet" : "it restarted 3 times");
            end_match(END_DESYNC, "The game went out of step and couldn't be repaired");
            return;
        }
        say("%s: everyone starts again from the last turn's save (%zu bytes)", why.c_str(), save.size());
        restart_pending = true;
        restart_save = save;
        for (int s = 1; s < seats; s++) {
            peers[s].restart_out.start(BLOB_RESTART, match_gen + 1, save);
        }
    }

    // Host: seat s's player is back in a new copy, which can only start the match from its beginning (0: nobody is, but
    // the games differ and no repair held): everyone does, from the last turn's save (the caller's, with again()). This
    // session ends with it, and says so to the others; the next one says it again to whoever didn't hear.
    void start_again(int s) {
        if (ended) {
            return;
        }
        if (cfg.returns >= MAX_RETURNS) {
            end_match(END_TIMEOUT, "The game closed again and again in the same turn", 1u << s);
            return;
        }
        ended = starts_again = true;
        match_gen = again_gen = cfg.gen + AGAIN_GENS;
        for (int k = 0; k < 3; k++) {
            for (int to = 1; to < seats; to++) {
                if (to != s) call_again(to);
            }
        }
    }

    void call_again(int to) {
        Writer w;
        head(w, AGAIN);
        send(to, w);
    }

    Result over() const { return starts_again ? Result::Again : Result::Ended; }

    // "Player 2 and Player 3", of a mask of seats.
    static std::string players(uint32_t who) {
        std::string text;
        for (int s = 0; s < MAX_SEATS; s++) {
            if (who & (1u << s)) {
                who &= ~(1u << s);
                text += (text.empty() ? "" : who ? ", " : " and ") + ("Player " + std::to_string(s + 1));
            }
        }
        return text;
    }

    // The players frame t waits for.
    uint32_t missing(uint32_t t) const {
        uint32_t who = 0;
        for (int s = 0; s < seats; s++) {
            if (s != seat && reps[s].upto <= t) who |= 1u << s;
        }
        return who;
    }

    // who: the players it ended for, a mask of seats the host tells the others (none: the host ended it).
    void end_match(uint32_t code, const std::string& why, uint32_t who = 0) {
        if (ended) {
            return;
        }
        ended = true;
        end_code = code;
        error = why;
        say("the match is over: %s", why.c_str());
        Writer w;
        head(w, BYE);
        w.u8(uint8_t(code));
        w.u8(uint8_t(who));
        for (int k = 0; k < 3; k++) {
            for (int s = 0; s < (host ? seats : 1); s++) {
                if (host && s == 0) continue;
                send(s, w);
            }
        }
        sync_relay();
        if (game.show_message) {
            game.show_message("The match is over", why);
        }
    }

    void send_due(bool force) {
        int64_t now = now_ms();
        uint32_t pos = pos_at(now_us());
        if (host) {
            for (int s = 1; s < seats; s++) {
                Peer& p = peers[s];
                send_blob(s, p.restart_out, now);
                // a report made here or come from another guest goes on at once
                bool fresh = false;
                for (int r = 0; r < seats; r++) {
                    fresh = fresh || (r != s && reps[r].upto > p.sent_upto[r]);
                }
                if (!fresh && !force && now - p.sent < RESEND_MS) {
                    continue;
                }
                p.sent = now;
                Writer w;
                head(w, FRAME);
                w.u32(reps[s].upto);
                w.u32(p.dig_upto);
                w.u8(uint8_t(want_delay[s]));
                w.u32(pos);
                w.u32(uint32_t(p.lead_in_last));
                w.u32(dump_req);
                bool rs_for = rs_seat == s;
                w.u32(rs_for ? rs_seq : 0);
                w.u32(rs_for ? rs_at : 0);
                w.u32(rs_for ? rs_from : 0);
                w.u8(uint8_t(ended ? end_code : uint32_t(END_NONE)));
                // every other seat's reports it hasn't got, each list a fair share of the room left
                int lists = 0;
                for (int r = 0; r < seats; r++) {
                    lists += r != s && reps[r].upto > p.have[r];
                }
                w.u8(uint8_t(lists));
                for (int r = 0; r < seats && lists > 0; r++) {
                    if (r == s || reps[r].upto <= p.have[r]) continue;
                    uint32_t first = std::max(p.have[r], reps[r].upto > RING ? reps[r].upto - RING + 1 : 0);
                    w.u8(uint8_t(r));
                    write_reports(w, reps[r], first, reps[r].upto, w.room() / size_t(lists--));
                    p.sent_upto[r] = reps[r].upto;
                }
                send(s, w);
            }
        } else {
            send_links(now);
            Reports& mine = reps[seat];
            bool fresh = mine.upto > sent_rep || dig_made > sent_dig;
            if (!fresh && !force && now - sent < RESEND_MS) {
                return;
            }
            sent = now;
            sent_rep = mine.upto;
            sent_dig = dig_made;
            Writer w;  // after the reports (they go first: the host's relay passes them on as they are)
            w.u8(uint8_t(seats - 1));
            for (int r = 0; r < seats; r++) {
                if (r == seat) continue;
                w.u8(uint8_t(r));
                w.u32(reps[r].upto);
            }
            uint32_t dn = std::min<uint32_t>(dig_made - dig_acked, DIGS_PER_PKT);
            w.u32(dig_acked);
            w.u8(uint8_t(dn));
            for (uint32_t i = 0; i < dn; i++) {
                w.u64(my_dig.get(dig_acked + i));
            }
            w.u32(g_rs_done);
            w.u8(uint8_t(g_rs_ok));
            w.u32(g_rs_bytes);
            w.u32(g_rs_missed);
            w.u32(pos);
            w.u32(uint32_t(peers[0].lead_in_last));
            w.u32(last_slack_end);
            w.u8(last_slack_known ? 1 : 0);
            for (int r = 0; r < seats; r++) {
                w.u32(uint32_t(last_slack[r]));
            }
            w.u8(unlinked());
            uint32_t first = std::max(rep_acked, mine.upto > RING ? mine.upto - RING + 1 : 0);
            Writer pkt;
            head(pkt, INPUT);
            write_reports(pkt, mine, first, mine.upto, pkt.room() > w.n ? pkt.room() - w.n : 0);
            pkt.bytes(w.buf, w.n);
            send(0, pkt);
        }
    }

    // A guest: the other guests (a bit by seat) whose straight link hasn't opened in LINK_WAIT_MS of the match.
    uint8_t unlinked() const {
        uint8_t m = 0;
        if (!started || ended || !links_since || now_ms() - links_since <= LINK_WAIT_MS) {
            return 0;
        }
        for (int k = 1; k < seats; k++) {
            if (k != seat && peers[k].known && !peers[k].link_heard) m |= uint8_t(1u << k);
        }
        return m;
    }

    // A guest: a PEER to each other guest, with this copy's reports it hasn't (the newest that fit; a probe's few).
    void send_links(int64_t now) {
        if (!started || ended) {
            return;
        }
        const Reports& mine = reps[seat];
        if (!links_since) links_since = now;
        for (int k = 1; k < seats; k++) {
            Peer& p = peers[k];
            if (k == seat || !p.known) continue;
            if (!p.link_heard && !p.link_told && now - links_since > LINK_WAIT_MS) {
                p.link_told = true;
                say("seat %d's player: no straight link after %.1f s; their pads come through the host", k,
                    LINK_WAIT_MS / 1000.0);
            }
            if (!p.link_to) continue;
            bool live = p.link_heard && now - p.link_heard < LINK_LIVE_MS;
            bool fresh = mine.upto > p.sent_upto[seat];
            if (live ? !fresh && now - p.link_sent < RESEND_MS : now - p.link_sent < LINK_PROBE_MS) {
                continue;
            }
            p.link_sent = now;
            p.sent_upto[seat] = mine.upto;
            Writer w;
            head(w, PEER);
            w.u32(reps[k].upto);
            // the newest only: an older gap is the host's FRAME's to fill
            uint32_t span = live ? LINK_SPAN : LINK_PROBE_SPAN;
            uint32_t first = std::max(p.have[seat], mine.upto > span ? mine.upto - span : 0);
            write_reports(w, mine, first, mine.upto, live ? w.room() : LINK_PROBE_BYTES);
            send(k, w);
        }
    }

    bool host_heard() const {
        return now_ms() - peers[0].heard < HOST_HEARD_MS;
    }

    void pump(bool force) {
        receive();
        make_frames();
        if (host) {
            host_compare();
        }
        send_due(force);
    }

    // Seconds with no word from the copy the frame waits for, past which the match ends. A guest who still hears the host
    // leaves it to the host, who knows which player is gone and tells everyone.
    int64_t wait_limit() const {
        return played < 60 ? std::max<int64_t>(int64_t(cfg.give_up_ms) * 3, cfg.wait_ms) : int64_t(cfg.wait_ms);
    }

    bool gave_up(int64_t since) {
        return now_ms() - since > wait_limit() + (!host && host_heard() ? HOST_ENDS_MS : 0);
    }

    // The box over a long wait. True: the host's player waits no more.
    bool say_waiting(uint32_t who, int64_t since, int64_t limit) {
        int64_t now = now_ms();
        if (!game.waiting || !who || now - since < WAIT_SAY_MS || now - last_wait_said < HOLD_EVERY_MS) {
            return false;
        }
        last_wait_said = now;
        Waiting w;
        w.who = who;
        w.seconds = uint32_t(std::max<int64_t>(0, limit - (now - since) + 999) / 1000);
        w.host = host;
        return game.waiting(w) && host;
    }

    // ---- repair, both sides ----
    // What a repair compares and brings over: RDRAM, then one area more with the processes' registers.
    static constexpr size_t REGISTERS = sizeof(PlaceLog::Process::registers);
    uint32_t rs_areas() const { return game.rdram_size / BUCKET_SIZE + 1; }

    void rs_take(const uint8_t* mem) {
        rs_mem.assign(mem, mem + game.rdram_size);
        mask.blank(rs_mem.data());
        rs_mem.resize(size_t(rs_areas()) * BUCKET_SIZE, 0);
        uint8_t* at = rs_mem.data() + game.rdram_size;
        for (const PlaceLog::Process& p : outside.processes) {
            if (at + REGISTERS > rs_mem.data() + rs_mem.size()) {
                break;
            }
            std::memcpy(at, p.registers.data(), REGISTERS);
            at += REGISTERS;
        }
    }

    // The guest, whose processes are the host's: the registers that came.
    void use_registers() {
        const uint8_t* at = rs_mem.data() + game.rdram_size;
        for (PlaceLog::Process& p : outside.processes) {
            if (at + REGISTERS > rs_mem.data() + rs_mem.size()) {
                break;
            }
            std::memcpy(p.registers.data(), at, REGISTERS);
            at += REGISTERS;
        }
        if (game.use_registers) {
            game.use_registers(outside.processes);
        }
    }

    // ---- repair, host side ----
    void host_snapshot(const uint8_t* mem) {
        rs_take(mem);
        uint32_t areas = rs_areas();
        rs_area.resize(areas);
        for (uint32_t b = 0; b < areas; b++) {
            rs_area[b] = area_hash(rs_mem.data(), b);
        }
        rs_have = true;
        rs_outside = outside;
        rs_last_at = place_log.last(rs_outside.processes, rs_from, peers[rs_seat].gaps_out);
        say_outside();
        save_rdram(mem, rs_at, "repair");
    }

    void rsync_head(Writer& w, uint8_t kind, uint32_t seq) {
        head(w, RSYNC);
        w.u32(seq);
        w.u8(kind);
    }

    // Which processes there are, and where their stacks are.
    static uint64_t processes_sum(const Game::Outside& o) {
        uint64_t sum = 0;
        for (const PlaceLog::Process& p : o.processes) {
            const uint32_t words[] = {p.key, p.entry, p.sp};
            sum = hash_words(reinterpret_cast<const uint8_t*>(words), sizeof words, sum);
        }
        return sum;
    }

    void say_outside() {
        say("outside the memory: build %016llx, the calls %016llx, %zu processes %016llx",
            (unsigned long long)outside.build, (unsigned long long)outside.exact, outside.processes.size(),
            (unsigned long long)processes_sum(outside));
    }

    // The host: this repair can't mend the guest's game.
    void another_place(int s, const char* what) {
        say("repair %u: seat %d's game is at another place in its code (%s): its memory alone can't mend it", rs_seq, s,
            what);
        rs_seat = -1;
        rs_have = false;
        host_restart("a repair can't mend it");
    }

    // The host, of another build than the guest: the guest says when each of its processes was last where it is now, while
    // the games were in step. Where this copy's was then where it is now, they are at the same place. For the rest it
    // asks the other way round (places.h).
    void compare_calls(Reader& r, int s) {
        const uint64_t build = r.u64();
        const uint8_t n = r.u8();
        std::vector<PlaceLog::Last> theirs(n);
        for (PlaceLog::Last& l : theirs) {
            l.ever = r.u8() != 0;
            l.frame = r.u32();
            l.key = r.u32();
            l.order = r.u16();
        }
        if (r.bad || !build || !rs_outside.build || build == rs_outside.build ||
            n != std::min(RS_PLACES, rs_outside.processes.size())) {
            return;  // RS_AREAS tells
        }
        std::vector<uint8_t> ask;
        for (uint8_t i = 0; i < n; i++) {
            const PlaceLog::Last &a = rs_last_at[i], &b = theirs[i];
            if (a.ever != b.ever || (!a.ever && a.order != b.order)) {
                another_place(s, "new calls");
                return;
            }
            if (b.ever && !place_log.was_at(rs_outside.processes[i], b.key, b.frame)) {
                ask.push_back(i);
            }
        }
        if (ask.empty()) {
            rs_same_calls = true;
            return;
        }
        Writer w;
        rsync_head(w, RS_ASK_WAS, rs_seq);
        w.u8(uint8_t(ask.size()));
        for (uint8_t i : ask) {
            w.u8(i);
            w.u32(rs_last_at[i].frame);
            w.u32(rs_last_at[i].key);
        }
        send(s, w);
    }

    void host_rsync(Reader& r, int s) {
        uint32_t seq = r.u32();
        uint8_t kind = r.u8();
        if (r.bad || s != rs_seat || seq != rs_seq || !rs_have) {
            return;  // (the guest asks again)
        }
        uint32_t areas = rs_areas();
        if (kind == RS_AREAS) {
            uint32_t part = r.u8();
            uint32_t from = part * RS_AREAS_PER_PKT;
            for (uint32_t i = 0; i < RS_AREAS_PER_PKT && from + i < areas; i++) {
                rs_their[from + i] = r.u64();
            }
            const uint64_t build = r.u64(), exact = r.u64(), processes = r.u64();
            if (r.bad || part >= rs_parts(areas)) {
                return;
            }
            if (processes != processes_sum(rs_outside)) {
                another_place(s, "other processes, or other stacks");
                return;
            }
            const bool one_build = build == rs_outside.build;
            if (build && one_build && exact != rs_outside.exact) {
                another_place(s, "calls");
                return;
            }
            rs_same_calls = rs_same_calls || (build && one_build);
            rs_their_got |= 1u << part;
            if (rs_their_got == (1u << rs_parts(areas)) - 1 && rs_ndiff < 0) {
                rs_diff.clear();
                for (uint32_t b = 0; b < areas; b++) {
                    if (rs_their[b] != rs_area[b]) {
                        rs_diff.push_back(b);
                    }
                }
                rs_ndiff = int(rs_diff.size());
                std::string where;
                for (size_t i = 0; i < rs_diff.size() && i < 12; i++) {
                    char one[32];
                    std::snprintf(one, sizeof one, " 0x%08X", 0x80000000u + rs_diff[i] * BUCKET_SIZE);
                    where += rs_diff[i] + 1 == areas ? " registers" : one;
                }
                // A web page's calls aren't known: other registers are all that may tell of another place.
                if (!build || !rs_outside.build) {
                    if (!rs_diff.empty() && rs_diff.back() + 1 == areas) {
                        another_place(s, "registers, and a web page can't tell its calls");
                        return;
                    }
                    rs_same_calls = true;
                }
                say("repair %u: %d areas of 32 KB differ:%s%s", rs_seq, rs_ndiff, where.c_str(),
                    rs_diff.size() > 12 ? " ..." : "");
            }
            if (rs_ndiff >= 0 && rs_same_calls) {
                Writer w;
                rsync_head(w, RS_DIFF, rs_seq);
                if (uint32_t(rs_ndiff) > RS_MAX_AREAS) {
                    w.u16(TOO_MANY);
                } else {
                    w.u16(uint16_t(rs_ndiff));
                    for (uint32_t b : rs_diff) {
                        w.u32(b);
                        w.u64(rs_area[b]);
                    }
                }
                send(s, w);
            }
        } else if (kind == RS_LAST) {
            compare_calls(r, s);
        } else if (kind == RS_WAS) {
            const uint8_t was = r.u8();
            if (r.bad) {
                return;
            }
            if (!was) {
                another_place(s, "calls");
                return;
            }
            rs_same_calls = true;
        } else if (kind == RS_ASK_PFP) {
            uint32_t b = r.u32();
            if (r.bad || b >= areas) {
                return;
            }
            Writer w;
            rsync_head(w, RS_PFP, rs_seq);
            w.u32(b);
            for (uint32_t i = 0; i < PIECES_PER_BUCKET; i++) {
                w.u64(piece_hash(rs_mem.data(), b * PIECES_PER_BUCKET + i));
            }
            send(s, w);
        } else if (kind == RS_ASK_PCS) {
            uint8_t n = r.u8();
            std::vector<uint32_t> ids;
            for (uint8_t i = 0; i < n && !r.bad; i++) {
                uint32_t id = r.u32();
                if (id < rs_mem.size() / PIECE_SIZE) {
                    ids.push_back(id);
                }
            }
            if (r.bad) {
                return;
            }
            for (size_t i = 0; i < ids.size(); i += RS_PER_PKT) {
                Writer w;
                rsync_head(w, RS_PCS, rs_seq);
                uint32_t k = uint32_t(std::min<size_t>(RS_PER_PKT, ids.size() - i));
                w.u8(uint8_t(k));
                for (uint32_t j = 0; j < k; j++) {
                    w.u32(ids[i + j]);
                    w.bytes(rs_mem.data() + size_t(ids[i + j]) * PIECE_SIZE, PIECE_SIZE);
                }
                send(s, w);
            }
        }
    }

    // ---- repair, guest side ----
    void guest_rsync(Reader& r) {
        uint32_t seq = r.u32();
        uint8_t kind = r.u8();
        if (r.bad || seq != g_rs_seq || g_rs_at == 0 || rs_mem.empty() || played != g_rs_at) {
            return;  // not stopped at that repair's frame
        }
        if (kind == RS_ASK_WAS) {
            uint8_t n = r.u8();
            bool was = true;
            for (uint8_t i = 0; i < n && !r.bad; i++) {
                const uint8_t which = r.u8();
                const uint32_t frame = r.u32(), key = r.u32();
                was = was && which < outside.processes.size() && place_log.was_at(outside.processes[which], key, frame);
            }
            if (r.bad) {
                return;
            }
            Writer w;
            rsync_head(w, RS_WAS, g_rs_seq);
            w.u8(was);
            send(0, w);
        } else if (kind == RS_DIFF && !g_diff_known) {
            uint16_t n = r.u16();
            if (r.bad) {
                return;
            }
            g_diff.clear();
            g_diff_hash.clear();
            if (n == TOO_MANY) {
                g_diff_known = true;
                g_rs_ok = 0;
                g_need_n = 0xFFFFFFFFu;  // too much differs
                return;
            }
            for (uint16_t i = 0; i < n && !r.bad; i++) {
                uint32_t b = r.u32();
                uint64_t h = r.u64();
                if (b < rs_areas()) {
                    g_diff.push_back(b);
                    g_diff_hash.push_back(h);
                }
            }
            if (r.bad) {
                g_diff.clear();
                g_diff_hash.clear();
                return;
            }
            g_diff_known = true;
            g_pfp_got.assign(g_diff.size(), false);
            g_need.assign(rs_mem.size() / PIECE_SIZE, 0);
            g_got.assign(rs_mem.size() / PIECE_SIZE, 0);
            g_need_n = g_got_n = 0;
        } else if (kind == RS_PFP && g_diff_known) {
            uint32_t b = r.u32();
            auto it = std::find(g_diff.begin(), g_diff.end(), b);
            if (r.bad || it == g_diff.end() || g_pfp_got[it - g_diff.begin()]) {
                return;
            }
            uint64_t theirs[PIECES_PER_BUCKET];
            for (uint32_t i = 0; i < PIECES_PER_BUCKET; i++) {
                theirs[i] = r.u64();
            }
            if (r.bad) {
                return;
            }
            g_pfp_got[it - g_diff.begin()] = true;
            for (uint32_t i = 0; i < PIECES_PER_BUCKET; i++) {
                uint32_t piece = b * PIECES_PER_BUCKET + i;
                if (piece_hash(rs_mem.data(), piece) != theirs[i] && !g_need[piece]) {
                    g_need[piece] = 1;
                    g_need_n++;
                }
            }
        } else if (kind == RS_PCS && g_diff_known) {
            uint8_t n = r.u8();
            for (uint8_t i = 0; i < n && !r.bad; i++) {
                uint32_t id = r.u32();
                const uint8_t* q = r.take(PIECE_SIZE);
                if (r.bad || id >= g_need.size() || !g_need[id] || g_got[id]) {
                    continue;
                }
                g_got[id] = 1;
                g_got_n++;
                g_rs_bytes += PIECE_SIZE;
                uint32_t lo = id * PIECE_SIZE;
                if (lo < game.rdram_size) {
                    mask.write_outside(rdram, lo, q, PIECE_SIZE);  // never into this copy's noise
                }
                std::memcpy(rs_mem.data() + lo, q, PIECE_SIZE);
            }
        }
    }

    // Stopped at the repair's frame: asks, takes the pieces, checks.
    void guest_repair() {
        rs_take(rdram);
        uint32_t areas = rs_areas();
        std::vector<uint64_t> own(areas);
        for (uint32_t b = 0; b < areas; b++) {
            own[b] = area_hash(rs_mem.data(), b);
        }
        std::vector<PlaceLog::Last> last_at = place_log.last(outside.processes, g_rs_from, gaps_out);
        last_at.resize(std::min(RS_PLACES, last_at.size()));
        say_outside();
        save_rdram(rdram, played, "repair");
        g_rs_bytes = 0;
        g_rs_ok = 0;
        g_diff_known = false;
        g_need_n = g_got_n = 0;
        int64_t t0 = now_ms(), last = 0, last_hold = 0;
        bool ok = false;
        say("repair %u: stopped at frame %u", g_rs_seq, played);
        while (!ended && !restart_pending) {
            int64_t now = now_ms();
            receive();
            if (g_diff_known && g_need_n == 0xFFFFFFFFu) {
                say("repair %u: too much differs (over %u areas)", g_rs_seq, RS_MAX_AREAS);
                break;
            }
            bool all_pfp = g_diff_known && std::all_of(g_pfp_got.begin(), g_pfp_got.end(), [](bool b) { return b; });
            if (all_pfp && g_got_n == g_need_n) {
                ok = true;
                for (size_t i = 0; i < g_diff.size(); i++) {
                    ok = ok && area_hash(rs_mem.data(), g_diff[i]) == g_diff_hash[i];
                }
                say("repair %u: %zu areas, %u pieces (%u bytes) taken: %s", g_rs_seq, g_diff.size(), g_got_n,
                    g_rs_bytes, ok ? "they match the host's now" : "they STILL differ");
                if (ok) {
                    use_registers();
                }
                break;
            }
            if (now - last >= 30) {
                last = now;
                if (!g_diff_known) {
                    Writer l;
                    rsync_head(l, RS_LAST, g_rs_seq);
                    l.u64(outside.build);
                    l.u8(uint8_t(last_at.size()));
                    for (const PlaceLog::Last& at : last_at) {
                        l.u8(at.ever);
                        l.u32(at.frame);
                        l.u32(at.key);
                        l.u16(uint16_t(at.order));
                    }
                    send(0, l);
                    for (uint32_t part = 0; part < rs_parts(areas); part++) {
                        Writer w;
                        rsync_head(w, RS_AREAS, g_rs_seq);
                        w.u8(uint8_t(part));
                        for (uint32_t i = 0; i < RS_AREAS_PER_PKT && part * RS_AREAS_PER_PKT + i < areas; i++) {
                            w.u64(own[part * RS_AREAS_PER_PKT + i]);
                        }
                        w.u64(outside.build);
                        w.u64(outside.exact);
                        w.u64(processes_sum(outside));
                        send(0, w);
                    }
                } else if (!all_pfp) {
                    int asked = 0;
                    for (size_t i = 0; i < g_diff.size() && asked < 8; i++) {
                        if (!g_pfp_got[i]) {
                            Writer w;
                            rsync_head(w, RS_ASK_PFP, g_rs_seq);
                            w.u32(g_diff[i]);
                            send(0, w);
                            asked++;
                        }
                    }
                } else {
                    uint32_t piece = 0, packets = 0;
                    uint32_t total = uint32_t(rs_mem.size() / PIECE_SIZE);
                    while (packets < RS_ASKS_AT_ONCE && piece < total) {
                        Writer w;
                        rsync_head(w, RS_ASK_PCS, g_rs_seq);
                        std::vector<uint32_t> ids;
                        for (; piece < total && ids.size() < RS_ASK; piece++) {
                            if (g_need[piece] && !g_got[piece]) {
                                ids.push_back(piece);
                            }
                        }
                        if (ids.empty()) {
                            break;
                        }
                        w.u8(uint8_t(ids.size()));
                        for (uint32_t id : ids) {
                            w.u32(id);
                        }
                        send(0, w);
                        packets++;
                    }
                }
                send_due(true);  // the host hears from it still
            }
            if (now - t0 > RS_GIVE_UP_MS) {
                say("repair %u: gave up after %lld ms", g_rs_seq, (long long)RS_GIVE_UP_MS);
                break;
            }
            if (now - t0 > HOLD_AFTER_MS) {
                hold(true, last_hold);
            }
            sock_wait(2);
        }
        if (now_ms() - t0 > HOLD_AFTER_MS) {
            hold(false, last_hold);
        }
        g_rs_done = g_rs_seq;
        g_rs_ok = ok ? 1 : 0;
        g_rs_at = 0;
        if (ok) {
            stats.repairs_ok++;
            gaps_out.push_back({g_rs_from, played});
        }
        stats.repairs++;
        stats.repair_bytes += g_rs_bytes;
        send_due(true);
    }

    // ---- restart ----
    Result finish_restart(Inputs& agreed_out, const Inputs& local) {
        int64_t t0 = now_ms(), last_hold = 0;
        if (host) {
            while (!ended) {
                pump(false);
                bool done = true;
                for (int s = 1; s < seats; s++) {
                    send_blob(s, peers[s].restart_out, now_ms());
                    done = done && peers[s].restart_out.done();
                }
                if (done) {
                    break;
                }
                if (gave_up(t0)) {
                    end_match(END_TIMEOUT, "A player didn't answer during a restart");
                    break;
                }
                hold(true, last_hold);
                sock_wait(2);
            }
        } else {
            while (!ended && !restart_in.complete) {
                pump(false);
                if (gave_up(t0)) {
                    end_match(END_TIMEOUT, "The host didn't answer during a restart");
                    break;
                }
                hold(true, last_hold);
                sock_wait(2);
            }
            restart_save = restart_in.data;
        }
        hold(false, last_hold);
        agreed_out = local;
        if (ended) {
            return over();
        }
        match_gen = host ? match_gen + 1 : restart_in.gen;
        stats.restarts++;
        say("restart %u: from the turn save (%zu bytes)", match_gen, restart_save.size());
        if (lag) std::fprintf(lag, "restart\n");
        if (rec) {
            Writer w;
            w.u32(NO_FRAME);  // a restart: a replay stops here
            std::fwrite(w.buf, 1, w.n, rec);
        }
        reset_lockstep();
        game.restart(restart_save);
        return Result::Restarted;
    }

    // ---- the delay and the pace ----

    // This copy's report at frame t, for frame t + delay, the delay moved toward the one wanted on the way: up at
    // once (the frames between get the last report again: a pad held a frame longer), down a frame at a time, on a
    // frame whose report is the same as the last (left out, it loses nothing).
    // Each report carries its facts' age: the frames from the one they were taken on (t) to the one they are for.
    void report(uint32_t t, const Inputs& local) {
        Reports& me = reps[seat];
        uint32_t goal = host ? want_delay[0] : want;
        int64_t now = now_us();
        if (goal > delay) {
            Inputs last = me.get(me.upto - 1);
            while (me.upto < t + goal) {
                last.age++;  // the same facts, for a frame later
                me.take(me.upto, last, now);
            }
            delay = goal;
        }
        Inputs mine = local;
        if (goal < delay && me.upto > t + 1) {
            Inputs last = me.get(me.upto - 1);
            mine.age = last.age;  // the same as the last but for when its facts were taken
            if (mine == last) {
                delay--;
                return;
            }
        }
        mine.age = delay;
        me.take(t + delay, mine, now);
    }

    // Once a window: the slack and the frame time summed up; the host moves the delays; every copy its pace.
    void end_window(uint32_t t) {
        for (int r = 0; r < MAX_SEATS; r++) {
            last_slack[r] = r == seat ? NO_SLACK : win_slack[r];
            win_slack[r] = NO_SLACK;
        }
        last_slack_end = t;
        last_slack_known = true;
        if (gaps.size() >= WINDOW / 2) {
            std::nth_element(gaps.begin(), gaps.begin() + gaps.size() / 2, gaps.end());
            period_us = std::clamp<int64_t>(gaps[gaps.size() / 2], 2000, 200000);
        }
        gaps.clear();
        for (int s = 0; s < (host ? seats : 1); s++) {
            if (host && s == 0) continue;
            peers[s].lead_in_last = peers[s].lead_in;
            peers[s].lead_in = NO_LEAD;
        }
        if (host) {
            tune(t);
        }
        pace();
    }

    // The delay (us) a seat's last n windows (2 or more) needed, but for a few hitches: the more delay one of them
    // asks for beyond the usual (their median), the more of them must. The worst asks for nothing alone, two for
    // HITCH_US more than the usual at most, three for twice that, and so on. To come down on fewer than RAISE_OVER,
    // the worst counts as a second would.
    int64_t needed_over(int r, uint32_t n) const {
        const bool few = n > RAISE_OVER && windows[r] < RAISE_OVER;
        n = std::min({n, windows[r], LOWER_OVER});
        int64_t v[LOWER_OVER] = {};
        for (uint32_t i = 0; i < n; i++) {
            v[i] = needed[r][(windows[r] - 1 - i) % LOWER_OVER];
        }
        std::sort(v, v + n, std::greater<>());
        const int64_t usual = v[n / 2];
        int64_t most = few ? std::min(v[0], usual + HITCH_US) : usual;
        for (uint32_t k = 1; k < n / 2; k++) {
            most = std::max(most, std::min(v[k], usual + k * HITCH_US));
        }
        return most;
    }

    // Host: each seat's delay, from its reports' slack at every other copy (the least). Each window says what delay
    // it needed: the one it had, less what its reports had to spare, or more what the latest of them was late. The
    // delay goes up to what the last RAISE_OVER windows needed and comes down to what the last LOWER_OVER did
    // (needed_over). One packet the network held up is a hitch that is over by the time the delay could change, and a
    // longer delay is felt in every press after it, so the worst window is left out; a second one that soon is the
    // network's way, and the delay stays up for it instead of going up and down, a hitch each time. That holds for a
    // little more delay only: a player's PC that stops for a third of a second now and then would have every press of
    // theirs come a third of a second late, so a long delay takes more such windows than a short one.
    // It goes up by half at most at a time (a long drop is no reason for a long delay after it), and only
    // windows that start after the last change took hold count. A copy that runs ahead of the seat (by its lead, the
    // pace's business) asks that much early: that much of a short slack is the pace's to mend, not the delay's (else
    // a copy that can't keep up would drive the others' delays up for nothing).
    void tune(uint32_t t) {
        int64_t P = std::max<int64_t>(period_us, 1);
        uint32_t settle = 3 * max_delay() + WINDOW / 2;
        int64_t ahead[MAX_SEATS] = {};  // us each copy runs ahead of the host
        for (int s = 1; s < seats; s++) {
            const Peer& p = peers[s];
            if (p.lead_in_last != NO_LEAD && p.lead_out != NO_LEAD) {
                ahead[s] = (int64_t(p.lead_out) - p.lead_in_last) / 2 * P / 1000;
            }
        }
        for (int r = 0; r < seats; r++) {
            int64_t m = INT64_MAX;
            bool all = true;
            for (int c = 0; c < seats; c++) {
                if (c == r) continue;
                bool known = c == 0 ? last_slack_known : peers[c].slack_known;
                uint32_t end = c == 0 ? last_slack_end : peers[c].slack_end;
                int32_t v = c == 0 ? last_slack[r] : peers[c].slack[r];
                bool fresh = int32_t(end + 1 - WINDOW - (changed_at[r] + settle)) >= 0;
                if (!known || v == NO_SLACK || !fresh) {
                    all = false;
                    continue;
                }
                m = std::min<int64_t>(m, v + std::max<int64_t>(0, ahead[c] - ahead[r]));
            }
            if (m == INT64_MAX || (!all && m >= 0)) {
                continue;
            }
            uint32_t cur = want_delay[r], next = cur;
            needed[r][windows[r]++ % LOWER_OVER] = int64_t(cur) * P - m;
            int64_t lately = windows[r] > 1 ? needed_over(r, RAISE_OVER) : 0;
            auto frames = [&](int64_t us) { return uint32_t(std::max<int64_t>((us + SLACK_MARGIN_US + P - 1) / P, 1)); };
            uint32_t down = frames(std::max(lately, needed_over(r, LOWER_OVER)));
            if (lately > int64_t(cur) * P) {
                next = std::min(frames(lately), cur + std::max(2u, cur / 2));
            } else if (down < cur && windows[r] >= (cur - down >= FAR_TOO_LONG ? LOWER_SOON : LOWER_LEAST)) {
                next = down;
            }
            next = std::clamp(std::max(next, floor_of(r)), 1u, MAX_DELAY);
            if (next != cur) {
                say("frame %u: seat %d's input delay %u -> %u (its reports' least slack %.1f ms, a frame %.1f ms)", t,
                    r, cur, next, m / 1000.0, P / 1000.0);
                want_delay[r] = next;
                changed_at[r] = t;
            }
        }
    }

    // The pace: a copy that runs ahead of the others (on a guest: of the host; on the host: of every guest) adds a
    // little to each frame (frame() hands out a tenth of a frame at most) until it is back in line. Ahead by x is
    // seen as packets from the others coming x frames later here than its own come there.
    void pace() {
        int32_t ahead = INT32_MAX;
        for (int s = 0; s < (host ? seats : 1); s++) {
            if (host && s == 0) continue;
            const Peer& p = peers[s];
            if (p.lead_in_last == NO_LEAD || p.lead_out == NO_LEAD) {
                return;
            }
            ahead = std::min(ahead, int32_t((int64_t(p.lead_in_last) - p.lead_out) / 2));
        }
        pace_left_us = ahead > 100 && ahead != INT32_MAX ? int64_t(ahead) * period_us / 1000 : 0;
    }

    // ---- one frame ----
    void fingerprint(uint8_t* mem, uint32_t t) {
        if (t == cfg.break_at && match_gen == 0 && cfg.break_offset + 4 <= game.rdram_size) {
            mem[cfg.break_offset] ^= 0x5A;  // a planted difference (MPNET_BREAK_AT), in the first match only
            say("frame %u: changed a byte at 0x%08X on purpose (MPNET_BREAK_AT)", t, 0x80000000u + cfg.break_offset);
        }
        dynamic.clear();
        uint32_t noise_mask = 0;
        if (game.dynamic_noise) {
            game.dynamic_noise(mem, dynamic, noise_mask);
        }
        mask.build(noise, noise_mask, dynamic, game.rdram_size);
        make_digest(mem, game.rdram_size, mask, 0, digest);
        if (!snap_frame.empty()) {
            uint32_t slot = t % snap_frame.size();
            std::memcpy(snaps.data() + size_t(slot) * game.rdram_size, mem, game.rdram_size);
            snap_frame[slot] = t;
        }
        if (game.outside) {
            outside = game.outside();
            place_log.add(t, outside.processes);
        }
        if (cfg.log_places) {
            std::fprintf(stderr, "[place] frame %u\n", t);
            for (const PlaceLog::Process& p : outside.processes) {
                std::fprintf(stderr, "[place] %08X entry %08X sp %08X calls %u registers %016llx\n", p.key, p.entry, p.sp,
                             p.calls,
                             (unsigned long long)hash_words(reinterpret_cast<const uint8_t*>(p.registers.data()),
                                                            REGISTERS, 0));
            }
        }
        if (t == cfg.dump_at) {
            save_rdram(mem, t, "MPNET_DUMP_AT");
        }
    }

    Result frame(uint8_t* mem, const Inputs& local, Inputs& out) {
        if (!started || ended) {
            out = local;
            return over();
        }
        rdram = mem;
        uint32_t t = played;
        int64_t asked = now_us();
        if (cfg.role == Role::Replay) {
            return replay_frame(mem, local, out);
        }
        fingerprint(mem, t);
        my_dig.put(t, digest.sum);
        dig_made = t + 1;
        if (host) {
            peers[0].dig.put(t, digest.sum);
            peers[0].dig_upto = t + 1;
        }
        if (dump_req && !dumped) {
            dumped = true;
            if (const uint8_t* m = snap_of(dump_req - 1)) {
                save_rdram(m, dump_req - 1, "first difference, asked by the host");
            } else {
                save_rdram(mem, t, "first difference, this frame's (MPNET_SNAPS keeps the very frame)");
            }
        }
        // a repair's frame
        if (host && rs_seat >= 0 && t == rs_at && !rs_have) {
            host_snapshot(mem);
        }
        if (!host && g_rs_at && t == g_rs_at) {
            guest_repair();
        }
        if (ask_us) {
            gaps.push_back(asked - ask_us);
        }
        prev_ask_us = ask_us;
        ask_us = asked;
        ask_t = t;
        report(t, local);
        pace_now_us = std::min(pace_left_us, period_us / 10);  // a tenth of a frame at most
        pace_left_us -= pace_now_us;
        // wait for frame t, in short steps (a packet wakes it at once)
        int64_t t0 = now_ms(), last_hold = 0;
        bool holding = false;
        pump(false);
        while (agreed_upto <= t && !ended && !restart_pending) {
            int64_t now = now_ms();
            if (now - t0 > HOLD_AFTER_MS) {
                if (!holding) stats.waits++;
                holding = true;
                hold(true, last_hold);
            }
            uint32_t who = missing(t);
            bool named = who && (host || host_heard());
            if (say_waiting(named ? who : 1u, t0, wait_limit())) {
                end_match(END_TIMEOUT, "You stopped waiting for " + players(who), who);
                break;
            }
            if (gave_up(t0)) {
                end_match(END_TIMEOUT, (named ? players(who) : std::string("The host")) + " stopped answering", who);
                break;
            }
            sock_wait(WAIT_STEP_MS);
            pump(false);
        }
        if (holding) {
            hold(false, last_hold);
            stats.wait_max_ms = std::max<uint32_t>(stats.wait_max_ms, uint32_t(now_ms() - t0));
        }
        if (ended) {
            out = local;
            return over();
        }
        if (restart_pending) {
            return finish_restart(out, local);
        }
        out = agreed.get(t);
        // the slack each seat's report for t had here: how long before this frame asked for it it came
        for (int r = 0; r < seats; r++) {
            if (r != seat && reps[r].has(t)) {
                int64_t s = std::clamp<int64_t>(asked - reps[r].at[t % RING], -1000000000, 1000000000);
                win_slack[r] = std::min<int32_t>(win_slack[r], int32_t(s));
            }
        }
        if (t % WINDOW == WINDOW - 1) {
            end_window(t);
        }
        if (rec) {
            Writer w;
            w.u32(t);
            write_inputs(w, out);
            w.u64(digest.sum);
            std::fwrite(w.buf, 1, w.n, rec);
        }
        if (lag) {
            std::fprintf(lag, "%u %lld %lld %u\n", t, (long long)asked, (long long)now_us(), delay);
        }
        played = t + 1;
        return Result::Playing;
    }

    // ---- replay ----
    bool replay_open() {
        play = std::fopen(cfg.replay.c_str(), "rb");
        if (!play) {
            error = "can't read the recording " + cfg.replay;
            return false;
        }
        uint8_t h[20];
        if (std::fread(h, 1, sizeof h, play) != sizeof h) {
            error = "the recording is empty";
            return false;
        }
        Reader r(h, sizeof h);
        uint32_t magic = r.u32(), version = r.u32();
        if (magic != 0x524E504Du || version < 1 || version > 3) {
            error = "not a netplay recording";
            return false;
        }
        play_version = version;
        int rec_seat = int(r.u32());
        seats = int(r.u32());
        delay = r.u32();
        uint8_t a[4] = {};
        if (version >= 2 && std::fread(a, 1, 4, play) != 4) {
            error = "the recording is cut short";
            return false;
        }
        play_aspect = aspect_of(uint32_t(a[0]) | uint32_t(a[1]) << 8 | uint32_t(a[2]) << 16 | uint32_t(a[3]) << 24);
        uint8_t n = 0;
        if (std::fread(&n, 1, 1, play) != 1) {
            error = "the recording is cut short";
            return false;
        }
        std::string id(n, '\0');
        if (n && std::fread(id.data(), 1, n, play) != n) {
            error = "the recording is cut short";
            return false;
        }
        seat = rec_seat;
        std::ifstream saved(cfg.replay + ".save", std::ios::binary);
        if (saved && game.use_save && game.save) {
            std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(saved)), std::istreambuf_iterator<char>());
            say("the match's save: %zu bytes", bytes.size());
            game.use_save(bytes);
        }
        say("replaying %s (%s, seat %d of %d, input delay %u, play aspect %.4f)", cfg.replay.c_str(), id.c_str(),
            rec_seat, seats, delay, play_aspect);
        started = true;
        return true;
    }

    Result replay_frame(uint8_t* mem, const Inputs& local, Inputs& out) {
        uint32_t t = played;
        uint8_t buf[4 + INPUT_WORDS * 4 + 8];
        bool with_age = play_version >= 3;  // before, a frame had no age word: its facts read as the delay old
        size_t size = sizeof buf - (with_age ? 0 : 4);
        if (std::fread(buf, 1, 4, play) != 4) {
            end_match(END_LEFT, "the recording ends here");
            out = local;
            return Result::Ended;
        }
        Reader head4(buf, 4);
        uint32_t f = head4.u32();
        if (f == NO_FRAME || std::fread(buf + 4, 1, size - 4, play) != size - 4) {
            end_match(END_LEFT, f == NO_FRAME ? "the recording restarted here" : "the recording ends here");
            out = local;
            return Result::Ended;
        }
        Reader r(buf + 4, size - 4);
        Inputs in = read_inputs(r, with_age);
        if (!with_age) {
            in.age = delay;
        }
        uint64_t sum = r.u64();
        fingerprint(mem, t);
        if (f != t) {
            end_match(END_LEFT, "the recording skips a frame");
            out = local;
            return Result::Ended;
        }
        if (digest.sum != sum) {
            stats.mismatches++;
            stats.first_difference = std::min(stats.first_difference, t);
            if (!replay_diff) {
                replay_diff = true;
                say("frame %u: DIFFERENT from the recording", t);
                save_rdram(mem, t, "first difference from the recording");
            }
        }
        out = in;
        played = t + 1;
        return Result::Playing;
    }
};

// ---- Session ----

Session::Session(Game game, Config config) : s_(std::make_unique<State>()) {
    s_->game = std::move(game);
    s_->cfg = std::move(config);
    s_->noise = s_->game.noise;
    if (s_->cfg.snaps > 0) {
        int n = std::min(s_->cfg.snaps, 64);
        s_->snaps.resize(size_t(n) * s_->game.rdram_size);
        s_->snap_frame.assign(size_t(n), NO_FRAME);
    }
    if (s_->cfg.role == Role::Join) {
        s_->seat = s_->cfg.want_seat;
    }
}

Session::~Session() = default;

void Session::use_socket(UdpSocket socket, std::function<bool(UdpSocket&, const uint8_t*, size_t)> drop) {
    s_->sock = std::move(socket);
    s_->drop = std::move(drop);
    s_->handed = true;
}

bool Session::connect() {
    switch (s_->cfg.role) {
        case Role::Host:
            return s_->host_connect();
        case Role::Join:
            return s_->guest_connect();
        case Role::Replay:
            return s_->replay_open();
        default:
            s_->error = "netplay is off";
            return false;
    }
}

Result Session::frame(uint8_t* rdram, const Inputs& local, Inputs& agreed) { return s_->frame(rdram, local, agreed); }

void Session::leave() {
    if (s_->started && !s_->ended && s_->cfg.role != Role::Replay) {
        s_->end_match(END_LEFT, "You left the match");
    }
}

Config Session::again() const {
    const State& s = *s_;
    Config c = s.cfg;
    c.again = true;
    c.port = local_port();
    c.seats = s.seats;
    c.gen = s.starts_again ? s.again_gen : s.cfg.gen + AGAIN_GENS;
    c.returns = s.cfg.returns + 1;
    c.go_on = s.party_saved;
    std::fill(std::begin(c.seat_secret), std::end(c.seat_secret), 0);
    if (s.host) {
        c.role = Role::Host;
        for (int k = 1; k < s.seats; k++) {
            c.seat_secret[k] = s.peers[k].secret;
            c.seat_addr[k] = s.peers[k].addr;
        }
    } else {
        c.role = Role::Join;
        c.want_seat = s.seat;
        c.host = s.peers[0].addr;
        c.seat_secret[s.seat] = s.peers[0].secret;
    }
    return c;
}

UdpSocket Session::take_socket() {
    s_->stop_inbox();
    return std::move(s_->sock);
}

bool Session::go_on() const { return s_->party_saved; }

void Session::turn_saved(bool party) {
    s_->party_saved = party;
    if (party) s_->cfg.returns = 0;
}

int Session::seat() const { return s_->seat; }
int Session::seats() const { return s_->seats; }
int Session::delay() const { return int(s_->delay); }
int Session::pace_us() const { return int(s_->pace_now_us); }
float Session::play_aspect() const { return s_->play_aspect; }
uint32_t Session::frame_number() const { return s_->played; }
const std::string& Session::error() const { return s_->error; }
const Stats& Session::stats() const { return s_->stats; }
const std::vector<std::string>& Session::refusal() const { return s_->refusal; }
int Session::port_seat(int port) const {
    return port >= 0 && port < PORTS && s_->pmap[port] ? (s_->pmap[port] - 1) / 4 : -1;
}
uint16_t Session::local_port() const { return s_->sock.is_open() ? s_->sock.local_addr().port : 0; }
Addr Session::local_addr6() const { return s_->sock.is_open() ? s_->sock.local_addr6() : Addr{}; }

// ---- the environment ----

namespace {
std::string env(const char* name) {
    const char* v = std::getenv(name);
    return v ? std::string(v) : std::string();
}

bool number(const std::string& s, unsigned long long& out) {
    if (s.empty()) {
        return false;
    }
    char* end = nullptr;
    out = std::strtoull(s.c_str(), &end, 0);
    return *end == 0;
}
}  // namespace

// Read whether or not the environment names a match: a room's match has its role and its players from the room.
void test_settings_from_env(Config& c) {
    unsigned long long n = 0;
    c.log_dir = env("MPNET_LOG");
    c.record = env("MPNET_RECORD");
    c.lag_log = env("MPNET_LAG");
    if (number(env("MPNET_DUMP_AT"), n)) c.dump_at = uint32_t(n);
    if (number(env("MPNET_PLACES"), n)) c.log_places = n != 0;
    std::string brk = env("MPNET_BREAK_AT");
    if (!brk.empty()) {
        size_t at = brk.find('@');
        if (number(brk.substr(0, at), n)) c.break_at = uint32_t(n);
        unsigned long long a = 0;
        if (at != std::string::npos && number(brk.substr(at + 1), a)) {
            c.break_offset = uint32_t(a >= 0x80000000ull ? a - 0x80000000ull : a) & ~3u;
        }
    }
    if (number(env("MPNET_SNAPS"), n)) c.snaps = int(n);
    if (number(env("MPNET_GIVE_UP"), n) && n > 0) c.give_up_ms = c.wait_ms = uint32_t(n * 1000);
    if (env("MPNET_NO_REPAIR") == "1") c.repair = false;
}

Config config_from_env(std::string& error) {
    Config c;
    error.clear();
    unsigned long long n = 0;
    std::string host = env("MPNET_HOST"), join = env("MPNET_JOIN"), replay = env("MPNET_REPLAY");
    auto bad = [&](const std::string& what) {
        error = what;
        c.role = Role::Off;
        return c;
    };
    if (!host.empty()) {
        if (!number(host, n) || n > 65535) return bad("MPNET_HOST takes a port number");
        c.role = Role::Host;
        c.port = uint16_t(n);
    } else if (!join.empty()) {
        size_t colon = join.rfind(':');
        unsigned long long port = 0;
        if (colon == std::string::npos || !number(join.substr(colon + 1), port) || port == 0 || port > 65535 ||
            !resolve(join.substr(0, colon).c_str(), uint16_t(port), c.host)) {
            return bad("MPNET_JOIN takes host:port, and " + join + " isn't one that resolves");
        }
        c.role = Role::Join;
        if (number(env("MPNET_PORT"), n) && n <= 65535) c.port = uint16_t(n);
    } else if (!replay.empty()) {
        c.role = Role::Replay;
        c.replay = replay;
    } else {
        return c;
    }
    if (number(env("MPNET_SEAT"), n)) c.want_seat = int(n);
    if (number(env("MPNET_SEATS"), n)) c.seats = int(n);
    if (number(env("MPNET_DELAY"), n)) c.delay = int(n);
    if (number(env("MPNET_KEY"), n)) c.key = n;
    test_settings_from_env(c);
    // a test tool (tools/netplay/emu.py): "seat=host:port,..." reaches those other guests there
    std::string via = env("MPNET_PEER_VIA") + ",";
    for (size_t i = 0, comma; (comma = via.find(',', i)) != std::string::npos; i = comma + 1) {
        std::string one = via.substr(i, comma - i);
        size_t eq = one.find('='), colon = one.rfind(':');
        unsigned long long s = 0, port = 0;
        if (eq == std::string::npos || colon == std::string::npos || colon < eq || !number(one.substr(0, eq), s) ||
            s < 1 || s >= MAX_SEATS || !number(one.substr(colon + 1), port) || port == 0 || port > 65535 ||
            !resolve(one.substr(eq + 1, colon - eq - 1).c_str(), uint16_t(port), c.peer_via[s])) {
            if (!one.empty()) return bad("MPNET_PEER_VIA takes seat=host:port,..., and " + one + " isn't one");
        }
    }
    c.port_map = env("MPNET_PORTS");
    return c;
}

bool online_menu_on() {
#ifdef __EMSCRIPTEN__
    return env("MPNET_ONLINE") == "1";  // not played between two real browsers yet
#else
    return env("MPNET_ONLINE") != "0";
#endif
}

// ---- a save with a program's own files after it ----

namespace {
constexpr uint8_t EXTRA_MARK[4] = {'M', 'P', 'X', 'S'};
constexpr uint8_t PARTY_MARK[4] = {'M', 'P', 'X', 'P'};

std::vector<uint8_t> join_marked(const std::vector<uint8_t>& game, const std::vector<uint8_t>& extra,
                                 const uint8_t* mark) {
    std::vector<uint8_t> out = game;
    out.insert(out.end(), extra.begin(), extra.end());
    for (int i = 0; i < 4; i++) {
        out.push_back(uint8_t(uint32_t(extra.size()) >> (8 * i)));
    }
    out.insert(out.end(), mark, mark + 4);
    return out;
}

void split_marked(const std::vector<uint8_t>& joined, std::vector<uint8_t>& game, std::vector<uint8_t>& extra,
                  const uint8_t* mark) {
    game = joined;
    extra.clear();
    size_t n = joined.size();
    if (n < 8 || !std::equal(mark, mark + 4, joined.end() - 4)) {
        return;
    }
    uint32_t size = 0;
    for (int i = 0; i < 4; i++) {
        size |= uint32_t(joined[n - 8 + i]) << (8 * i);
    }
    if (size > n - 8) {
        return;
    }
    game.assign(joined.begin(), joined.end() - 8 - size);
    extra.assign(joined.end() - 8 - size, joined.end() - 8);
}
}  // namespace

std::vector<uint8_t> join_save(const std::vector<uint8_t>& game, const std::vector<uint8_t>& extra) {
    return join_marked(game, extra, EXTRA_MARK);
}

void split_save(const std::vector<uint8_t>& joined, std::vector<uint8_t>& game, std::vector<uint8_t>& extra) {
    split_marked(joined, game, extra, EXTRA_MARK);
}

std::vector<uint8_t> join_party(const std::vector<uint8_t>& save, const std::vector<uint8_t>& party) {
    return join_marked(save, party, PARTY_MARK);
}

void split_party(const std::vector<uint8_t>& joined, std::vector<uint8_t>& save, std::vector<uint8_t>& party) {
    split_marked(joined, save, party, PARTY_MARK);
}

bool add_to_party(std::vector<uint8_t>& joined, size_t at, const std::vector<uint8_t>& bytes) {
    std::vector<uint8_t> save, party;
    split_party(joined, save, party);
    if (at > party.size() || bytes.size() > party.size() - at ||
        std::equal(bytes.begin(), bytes.end(), party.begin() + std::ptrdiff_t(at))) {
        return false;
    }
    std::copy(bytes.begin(), bytes.end(), party.begin() + std::ptrdiff_t(at));
    joined = join_party(save, party);
    return true;
}

}  // namespace netplay
