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
//   INPUT     guest -> host   its reports and fingerprints the host hasn't acknowledged; a repair's outcome
//   FRAME     host -> guest   the agreed frames the guest hasn't acknowledged; a dump request; a repair's frame;
//                             the match's end
//   RSYNC     either way      a repair's questions (guest) and answers (host)
//   BYE       either way      the match is over
#include "netplay.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace netplay {

bool Inputs::operator==(const Inputs& o) const {
    if (facts != o.facts) {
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
constexpr uint8_t VERSION = 1;
constexpr uint32_t RING = 256;           // frames of reports, fingerprints and agreed frames kept
// Every packet repeats all the frames the other side hasn't confirmed, as many as fit in one datagram:
constexpr uint32_t AGREED_PER_PKT = 24;  // FRAME: 24 agreed frames (52 bytes each)
constexpr uint32_t REPS_PER_PKT = 20;    // INPUT: 20 reports and 30 fingerprints (8 bytes each)
constexpr uint32_t DIGS_PER_PKT = 30;
constexpr size_t MAX_PACKET = 1400;
constexpr int HS_SAMPLES = 25;           // ping samples before joining
constexpr uint32_t CHUNK = 1024;         // a blob's piece
constexpr uint32_t BLOB_WINDOW = 8;      // pieces sent ahead of the acknowledged ones
constexpr uint32_t MAX_BLOB = 1u << 20;
constexpr int64_t RESEND_MS = 10;
constexpr int64_t HOLD_AFTER_MS = 50;    // a wait this long shows the hold
constexpr int64_t HOLD_EVERY_MS = 16;
// Repair (his Lobby v2 group 7).
constexpr uint32_t RS_TRIES = 3;
constexpr uint32_t RS_CHECK = 60;        // frames a repair must hold before its tries are given back
constexpr int64_t RS_GIVE_UP_MS = 20000;
constexpr uint32_t RS_MAX_AREAS = 100;   // more differ than this (3 MB): restart instead
constexpr uint32_t RS_PER_PKT = 5;       // pieces in one RSYNC
constexpr uint32_t RS_ASK = 30;          // pieces asked for in one RSYNC
constexpr uint32_t RS_ASKS_AT_ONCE = 4;  // RSYNCs asking for pieces each resend
constexpr uint32_t MAX_RESTARTS = 3;
constexpr uint32_t NO_FRAME = 0xFFFFFFFFu;

enum Type : uint8_t { HELLO = 1, PONG, BLOB, BLOB_ACK, JOIN, VERDICT, INPUT, FRAME, RSYNC, BYE };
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
enum RsKind : uint8_t { RS_AREAS = 1, RS_DIFF, RS_ASK_PFP, RS_PFP, RS_ASK_PCS, RS_PCS };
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
}

Inputs read_inputs(Reader& r) {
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
    return in;
}

// The input delay for the worst ping: his, a frame for every 33 ms of round trip, 2 to 20.
uint32_t delay_for_ping(uint32_t ms) { return std::clamp<uint32_t>(((ms + 15) * 3 + 99) / 100, 2, 20); }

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

}  // namespace

// Everything about one other copy: on the host, a guest (by seat); on a guest, [0] is the host.
struct Peer {
    bool known = false;
    Addr addr;
    int64_t heard = 0;
    // connecting (host)
    std::vector<int64_t> pongs;
    uint32_t ping = 0;
    bool ping_known = false;
    float aspect = 0.0f;  // its window's shape (0: none)
    BlobIn set_in;
    bool accepted = false, refused = false;
    std::vector<std::string> refusal;
    BlobOut start_out, restart_out;
    // the lockstep (host, about this guest)
    InputRing rep;
    uint32_t rep_upto = 0;  // reports for every target below this are in
    SumRing dig;
    uint32_t dig_upto = 0;
    uint32_t cmp_next = 0;
    uint32_t agr_acked = 0;  // it has every agreed frame below this
    int64_t sent = 0;
    uint32_t sent_agreed = 0;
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
    uint32_t delay = 2;
    float play_aspect = 0.0f;  // the window shape the match plays by (Session::play_aspect)
    uint8_t pmap[PORTS] = {};  // per game port: 0 none, else seat * 4 + controller + 1
    uint32_t match_gen = 0;    // restarts so far: packets of another match are dropped
    bool started = false;
    bool ended = false;
    Peer peers[MAX_SEATS];
    // the lockstep
    uint32_t played = 0;       // frames played: the next is this
    InputRing agreed;
    uint32_t agreed_upto = 0;  // every agreed frame below this is here (host: made)
    InputRing my_rep;          // guest: own reports by target frame
    uint32_t rep_made = 0, rep_acked = 0;
    SumRing my_dig;            // own fingerprints' sums by frame
    uint32_t dig_made = 0, dig_acked = 0;
    int64_t sent = 0;
    uint32_t sent_rep = 0, sent_dig = 0;
    uint8_t waiting = 0;       // guest: the seats the host waits for
    // the fingerprint
    std::vector<NoiseRange> noise;
    std::vector<Range> dynamic;
    Mask mask;
    Digest digest;
    uint8_t* rdram = nullptr;  // this frame's (repair writes into it)
    std::vector<uint8_t> snaps;
    std::vector<uint32_t> snap_frame;
    uint32_t dump_req = 0;     // frame + 1 every copy saves (host: asked; guest: heard)
    bool dumped = false;
    // repair, host
    uint32_t rs_seq = 0, rs_at = 0;
    int rs_seat = -1;
    bool rs_have = false;
    std::vector<uint8_t> rs_mem;
    std::vector<uint64_t> rs_area, rs_their;
    uint32_t rs_their_got = 0;
    int rs_ndiff = -1;
    std::vector<uint32_t> rs_diff;
    // repair, guest
    uint32_t g_rs_seq = 0, g_rs_at = 0;  // the repair it was told of (0: none)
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
    BlobIn start_in;
    uint32_t end_code = END_NONE;
    // recording / replay
    FILE* rec = nullptr;
    std::vector<uint8_t> match_save;  // the save the match started from (the host's), for the recording
    FILE* play = nullptr;
    bool replay_diff = false;
    FILE* lag = nullptr;  // MPNET_LAG: a line a frame, "frame asked_us played_us delay"

    ~State() {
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
            log = std::fopen(path.c_str(), "w");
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

    void send(int to, const Writer& w) {
        if (!w.over && peers[to].known) {
            // a punched socket is connected to its one peer, and some systems refuse sendto on it
            if (!sock.send_to(peers[to].addr, w.buf, w.n) && handed) {
                sock.send(w.buf, w.n);
            }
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
        say("hosting on port %u for %d players", sock.local_addr().port, seats);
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
                    send_blob(s, peers[s].start_out, now);
                    done = done && peers[s].start_out.done();
                }
                if (done) {
                    break;
                }
            }
            if (now - t0 > int64_t(cfg.give_up_ms) * 3) {
                error = "not every player connected in time";
                say("%s", error.c_str());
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
        delay = cfg.delay > 0 ? uint32_t(std::clamp(cfg.delay, 1, 60)) : delay_for_ping(worst);
        make_port_map();
        // The widest window in the room: no player's picture is wider than the one the game keeps its cameras and
        // stages for, so nobody sees past a map's edge.
        play_aspect = aspect_of(aspect_bits(game.window_aspect ? game.window_aspect() : 0.0f));
        for (int s = 1; s < seats; s++) {
            play_aspect = std::max(play_aspect, peers[s].aspect);
        }
        std::vector<uint8_t> save = game.save ? game.save() : std::vector<uint8_t>{};
        auto options = set_options(mine);
        say("everyone is in: worst ping %u ms, input delay %u frames, play aspect %.4f, save %zu bytes", worst, delay,
            play_aspect, save.size());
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
            peers[s].start_out.start(BLOB_START, 1, std::move(b));
        }
        match_save = save;
        if (game.use_save && game.save) {
            game.use_save(save);  // the host plays on online.bin too, so its own save is untouched by the match
        }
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
                    send(0, w);
                } else if (stage == 1) {
                    head(w, JOIN);
                    w.u32(ping);
                    w.u32(aspect_bits(game.window_aspect ? game.window_aspect() : 0.0f));
                    send(0, w);
                }
            }
            if (stage == 1) {
                send_blob(0, set_out, now);
            }
            if (now - t0 > int64_t(cfg.give_up_ms)) {
                error = "no answer from the host at " + to_string(cfg.host);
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
        delay = r.u8();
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
        if (r.bad || delay < 1 || delay > 60 || seats < 2 || seats > MAX_SEATS || seat < 1 || seat >= seats ||
            (aspect != 0 && play_aspect == 0.0f)) {
            error = "the host's start makes no sense";
            say("%s", error.c_str());
            return false;
        }
        stats.ping_ms = ping;
        say("in: seat %d of %d, input delay %u frames, play aspect %.4f, %zu host options, save %u bytes", seat, seats,
            delay, play_aspect, options.size(), n);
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

    void begin_match() {
        started = true;
        reset_lockstep();
        if (!cfg.lag_log.empty() && !lag) {
            lag = std::fopen(cfg.lag_log.c_str(), "w");
            if (lag) {
                std::fprintf(lag, "# netplay lag: seat %d of %d; frame, asked and played (steady clock, us), delay\n",
                             seat, seats);
            }
        }
        if (!cfg.record.empty() && !rec) {
            rec = std::fopen(cfg.record.c_str(), "wb");
            if (rec) {
                Writer w;
                w.u32(0x524E504Du);  // "MPNR"
                w.u32(2);
                w.u32(uint32_t(seat));
                w.u32(uint32_t(seats));
                w.u32(delay);
                w.u32(aspect_bits(play_aspect));  // since version 2
                w.text(game.id);
                std::fwrite(w.buf, 1, w.n, rec);
                // The save the match started from, beside it: a replay of a real game starts from it too.
                if (FILE* f = match_save.empty() ? nullptr : std::fopen((cfg.record + ".save").c_str(), "wb")) {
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
        my_rep.clear();
        rep_made = rep_acked = delay;  // targets below the delay have no reports
        my_dig.clear();
        dig_made = dig_acked = 0;
        sent_rep = sent_dig = 0;
        for (Peer& p : peers) {
            p.rep.clear();
            p.rep_upto = delay;
            p.dig.clear();
            p.dig_upto = 0;
            p.cmp_next = 0;
            p.agr_acked = 0;
            p.sent_agreed = 0;
            p.rs_tries = 0;
            p.rs_last = 0;
            p.said_desync = false;
            p.heard = now_ms();
        }
        rs_seat = -1;
        rs_at = 0;
        rs_have = false;
        g_rs_at = 0;
        dump_req = 0;
        dumped = false;
        restart_pending = false;
    }

    // ---- receiving ----
    void sock_wait(int ms) {
        // (recv_from with a timeout waits for one; it is put back by handling it at once)
        uint8_t buf[MAX_PACKET + 64];
        Addr from;
        int n = sock.recv_from(buf, sizeof buf, from, ms);
        if (n > 0) {
            handle(buf, size_t(n), from);
        }
    }

    void receive() {
        uint8_t buf[MAX_PACKET + 64];
        for (int k = 0; k < 1000; k++) {
            Addr from;
            int n = sock.recv_from(buf, sizeof buf, from, 0);
            if (n <= 0) {
                break;
            }
            handle(buf, size_t(n), from);
        }
    }

    void handle(const uint8_t* data, size_t size, Addr from) {
        if (drop && drop(sock, data, size)) {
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
        if (r.bad || key != cfg.key) {
            return;
        }
        if (host) {
            host_handle(r, type, from_seat, gen, from);
        } else {
            guest_handle(r, type, from_seat, gen, from);
        }
    }

    // The seat a HELLO from this address gets (-1: none free).
    int seat_for(Addr from, int want) {
        for (int s = 1; s < seats; s++) {
            if (peers[s].known && peers[s].addr == from) {
                return s;
            }
        }
        auto free = [&](int s) { return !peers[s].known || peers[s].refused; };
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
            if (started) {
                return;
            }
            uint32_t t = r.u32();
            int got = seat_for(from, s);
            if (got < 0) {
                return;
            }
            Peer& p = peers[got];
            if (!p.known || p.addr != from) {
                p = Peer{};
                p.known = true;
                p.addr = from;
                say("player at %s takes seat %d", to_string(from).c_str(), got);
            }
            p.heard = now;
            Writer w;
            head(w, PONG);
            w.u32(t);
            w.u8(uint8_t(got));
            w.u8(uint8_t(seats));
            send(got, w);
            return;
        }
        if (s < 1 || s >= seats || !peers[s].known) {
            return;
        }
        Peer& p = peers[s];
        if (p.addr != from) {
            // A router can give a player a new port in the middle of a match: its packets carry its seat and the key.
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
                uint32_t aspect = r.u32();
                if (r.bad || started) {
                    break;
                }
                p.ping = ping;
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
                    end_match(END_LEFT, "Player " + std::to_string(s + 1) + " left the match");
                }
                break;
        }
    }

    void host_input(Reader& r, int s) {
        Peer& p = peers[s];
        uint32_t agr_have = r.u32();
        uint32_t first = r.u32();
        uint8_t n = r.u8();
        for (uint32_t i = 0; i < n && !r.bad; i++) {
            Inputs in = read_inputs(r);
            uint32_t f = first + i;
            if (!r.bad && f >= p.rep_upto && f < p.rep_upto + RING) {
                p.rep.put(f, in);
            }
        }
        while (p.rep.has(p.rep_upto)) {
            p.rep_upto++;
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
        if (r.bad) {
            return;
        }
        p.agr_acked = std::max(p.agr_acked, std::min(agr_have, agreed_upto));
        if (rs_seat == s && rs_done == rs_seq && rs_seq) {
            stats.repair_bytes += rs_bytes;
            if (rs_ok) {
                stats.repairs_ok++;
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
        if (from != h.addr) {
            say("the host is now at %s (was %s)", to_string(from).c_str(), to_string(h.addr).c_str());
            h.addr = from;
        }
        h.heard = now_ms();
        switch (type) {
            case PONG: {
                uint32_t t = r.u32();
                uint8_t got = r.u8();
                uint8_t n = r.u8();
                if (r.bad || started || got < 1 || got >= MAX_SEATS) {
                    break;
                }
                seat = got;
                seats = n;
                h.pongs.push_back(std::max<int64_t>(0, int64_t(uint32_t(now_ms()) - t)));
                break;
            }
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
            case RSYNC:
                if (gen == match_gen && started) {
                    guest_rsync(r);
                }
                break;
            case BYE:
                if (started && !ended) {
                    uint8_t code = r.u8();
                    end_match(code == END_DESYNC ? END_DESYNC : END_LEFT,
                              code == END_DESYNC ? "The game went out of step and couldn't be repaired"
                                                 : "The host ended the match");
                }
                break;
        }
    }

    void guest_frame(Reader& r) {
        uint32_t rep_have = r.u32();
        uint32_t dig_have = r.u32();
        uint32_t first = r.u32();
        uint8_t n = r.u8();
        for (uint32_t i = 0; i < n && !r.bad; i++) {
            Inputs in = read_inputs(r);
            uint32_t f = first + i;
            if (!r.bad && f >= agreed_upto && f < agreed_upto + RING) {
                agreed.put(f, in);
            }
        }
        while (agreed.has(agreed_upto)) {
            agreed_upto++;
        }
        uint32_t dump = r.u32();
        uint32_t seq = r.u32(), rs_at_frame = r.u32();
        uint8_t ended_code = r.u8();
        uint8_t wait_mask = r.u8();
        if (r.bad) {
            return;
        }
        rep_acked = std::max(rep_acked, std::min(rep_have, rep_made));
        dig_acked = std::max(dig_acked, std::min(dig_have, dig_made));
        waiting = wait_mask;
        if (dump && !dump_req) {
            dump_req = dump;
        }
        if (seq && seq > g_rs_seq) {
            g_rs_seq = seq;
            if (played > rs_at_frame) {
                g_rs_missed = seq;  // past it already: the host picks another
            } else {
                g_rs_at = rs_at_frame;
                g_diff_known = false;
            }
        }
        if (ended_code != END_NONE && !ended) {
            end_match(ended_code, ended_code == END_DESYNC ? "The game went out of step and couldn't be repaired"
                                                           : "The host ended the match");
        }
    }

    // ---- the lockstep ----
    Inputs start_frame() const {
        Inputs a;
        a.facts = 0xFFFFFFFFu;
        for (int p = 0; p < PORTS; p++) {
            a.err[p] = pmap[p] ? 0 : NO_CONTROLLER;
        }
        return a;
    }

    // Host: every agreed frame whose reports are all in.
    void make_frames() {
        while (true) {
            uint32_t f = agreed_upto;
            Inputs a;
            if (f < delay) {
                a = start_frame();
            } else {
                bool all = true;
                for (int s = 0; s < seats; s++) {
                    all = all && peers[s].rep_upto > f;
                }
                if (!all) {
                    return;
                }
                for (int s = 0; s < seats; s++) {
                    a.facts |= peers[s].rep.get(f).facts;
                }
                for (int p = 0; p < PORTS; p++) {
                    if (!pmap[p]) {
                        a.err[p] = NO_CONTROLLER;
                        continue;
                    }
                    const Inputs& from = peers[(pmap[p] - 1) / 4].rep.get(f);
                    int c = (pmap[p] - 1) % 4;
                    for (int k = 0; k < READS; k++) {
                        a.pads[p][k] = from.pads[c][k];
                    }
                    a.err[p] = from.err[c];
                }
            }
            agreed.put(f, a);
            agreed_upto = f + 1;
        }
    }

    uint8_t host_waiting_for() const {
        uint8_t m = 0;
        for (int s = 0; s < seats; s++) {
            if (peers[s].rep_upto <= agreed_upto && agreed_upto >= delay) {
                m |= uint8_t(1u << s);
            }
        }
        return m;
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
                } else if (p.rs_tries && rs_seat != s && f > p.rs_last + RS_CHECK) {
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
        // a frame the guest can't have played yet: it has at most the agreed frames made so far
        rs_at = agreed_upto + std::min<uint32_t>(2 * delay + 6, 120) + 15;
        p.rs_last = rs_at;
        rs_have = false;
        rs_ndiff = -1;
        rs_their_got = 0;
        rs_their.assign(game.rdram_size / BUCKET_SIZE, 0);
        say("seat %d: repair %u (try %u of %u) at frame %u", s, rs_seq, p.rs_tries, RS_TRIES, rs_at);
    }

    void host_restart(const std::string& why) {
        if (restart_pending || ended) {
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

    void end_match(uint32_t code, const std::string& why) {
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
        for (int k = 0; k < 3; k++) {
            for (int s = 0; s < (host ? seats : 1); s++) {
                if (host && s == 0) continue;
                send(s, w);
            }
        }
        if (game.show_message) {
            game.show_message("The match is over", why);
        }
    }

    void send_due(bool force) {
        int64_t now = now_ms();
        if (host) {
            uint8_t wait_mask = host_waiting_for();
            for (int s = 1; s < seats; s++) {
                Peer& p = peers[s];
                send_blob(s, p.restart_out, now);
                bool fresh = agreed_upto > p.sent_agreed;
                if (!fresh && !force && now - p.sent < RESEND_MS) {
                    continue;
                }
                p.sent = now;
                p.sent_agreed = agreed_upto;
                Writer w;
                head(w, FRAME);
                w.u32(p.rep_upto);
                w.u32(p.dig_upto);
                uint32_t first = std::max(p.agr_acked, agreed_upto > RING ? agreed_upto - RING : 0);
                uint32_t n = std::min<uint32_t>(agreed_upto - first, AGREED_PER_PKT);
                w.u32(first);
                w.u8(uint8_t(n));
                for (uint32_t i = 0; i < n; i++) {
                    write_inputs(w, agreed.get(first + i));
                }
                w.u32(dump_req);
                bool rs_for = rs_seat == s;
                w.u32(rs_for ? rs_seq : 0);
                w.u32(rs_for ? rs_at : 0);
                w.u8(uint8_t(ended ? end_code : END_NONE));
                w.u8(wait_mask);
                send(s, w);
            }
        } else {
            bool fresh = rep_made > sent_rep || dig_made > sent_dig;
            if (!fresh && !force && now - sent < RESEND_MS) {
                return;
            }
            sent = now;
            sent_rep = rep_made;
            sent_dig = dig_made;
            Writer w;
            head(w, INPUT);
            w.u32(agreed_upto);
            uint32_t n = std::min<uint32_t>(rep_made - rep_acked, REPS_PER_PKT);
            w.u32(rep_acked);
            w.u8(uint8_t(n));
            for (uint32_t i = 0; i < n; i++) {
                write_inputs(w, my_rep.get(rep_acked + i));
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
            send(0, w);
        }
    }

    void pump(bool force) {
        receive();
        if (host) {
            make_frames();
            host_compare();
        }
        send_due(force);
    }

    // Seconds with no word from the copy the frame waits for, past which the match ends.
    bool gave_up(int64_t since) {
        int64_t limit = int64_t(cfg.give_up_ms) * (played < 60 ? 3 : 1);
        return now_ms() - since > limit;
    }

    // ---- repair, host side ----
    void host_snapshot(const uint8_t* mem) {
        rs_mem.assign(mem, mem + game.rdram_size);
        mask.blank(rs_mem.data());
        uint32_t areas = game.rdram_size / BUCKET_SIZE;
        rs_area.resize(areas);
        for (uint32_t b = 0; b < areas; b++) {
            rs_area[b] = area_hash(rs_mem.data(), b);
        }
        rs_have = true;
        save_rdram(mem, rs_at, "repair");
    }

    void rsync_head(Writer& w, uint8_t kind, uint32_t seq) {
        head(w, RSYNC);
        w.u32(seq);
        w.u8(kind);
    }

    void host_rsync(Reader& r, int s) {
        uint32_t seq = r.u32();
        uint8_t kind = r.u8();
        if (r.bad || s != rs_seat || seq != rs_seq || !rs_have) {
            return;  // (the guest asks again)
        }
        uint32_t areas = game.rdram_size / BUCKET_SIZE;
        if (kind == RS_AREAS) {
            uint32_t half = r.u8();
            uint32_t from = half * 128;
            for (uint32_t i = 0; i < 128 && from + i < areas; i++) {
                rs_their[from + i] = r.u64();
            }
            if (r.bad || half > 1) {
                return;
            }
            rs_their_got |= 1u << half;
            if (rs_their_got == 3 && rs_ndiff < 0) {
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
                    where += one;
                }
                say("repair %u: %d areas of 32 KB differ:%s%s", rs_seq, rs_ndiff, where.c_str(),
                    rs_diff.size() > 12 ? " ..." : "");
            }
            if (rs_ndiff >= 0) {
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
                if (id < game.rdram_size / PIECE_SIZE) {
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
        if (kind == RS_DIFF && !g_diff_known) {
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
                if (b < game.rdram_size / BUCKET_SIZE) {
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
            g_need.assign(game.rdram_size / PIECE_SIZE, 0);
            g_got.assign(game.rdram_size / PIECE_SIZE, 0);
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
                mask.write_outside(rdram, lo, q, PIECE_SIZE);  // never into this copy's noise
                std::memcpy(rs_mem.data() + lo, q, PIECE_SIZE);
            }
        }
    }

    // Stopped at the repair's frame: asks, takes the pieces, checks.
    void guest_repair() {
        rs_mem.assign(rdram, rdram + game.rdram_size);
        mask.blank(rs_mem.data());
        uint32_t areas = game.rdram_size / BUCKET_SIZE;
        std::vector<uint64_t> own(areas);
        for (uint32_t b = 0; b < areas; b++) {
            own[b] = area_hash(rs_mem.data(), b);
        }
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
                break;
            }
            if (now - last >= 30) {
                last = now;
                if (!g_diff_known) {
                    for (uint8_t half = 0; half < 2; half++) {
                        Writer w;
                        rsync_head(w, RS_AREAS, g_rs_seq);
                        w.u8(half);
                        for (uint32_t i = 0; i < 128 && half * 128 + i < areas; i++) {
                            w.u64(own[half * 128 + i]);
                        }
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
                    uint32_t total = game.rdram_size / PIECE_SIZE;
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
            return Result::Ended;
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
        if (t == cfg.dump_at) {
            save_rdram(mem, t, "MPNET_DUMP_AT");
        }
    }

    Result frame(uint8_t* mem, const Inputs& local, Inputs& out) {
        if (!started || ended) {
            out = local;
            return Result::Ended;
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
        // this copy's report, for frame t + delay
        uint32_t target = t + delay;
        if (host) {
            peers[0].rep.put(target, local);
            peers[0].rep_upto = target + 1;
        } else {
            my_rep.put(target, local);
            rep_made = target + 1;
        }
        // wait for frame t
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
            if (gave_up(t0)) {
                end_match(END_TIMEOUT, host ? "A player stopped answering" : "The host stopped answering");
                break;
            }
            sock_wait(2);
            pump(false);
        }
        if (holding) {
            hold(false, last_hold);
            stats.wait_max_ms = std::max<uint32_t>(stats.wait_max_ms, uint32_t(now_ms() - t0));
        }
        if (restart_pending) {
            return finish_restart(out, local);
        }
        if (ended) {
            out = local;
            return Result::Ended;
        }
        out = agreed.get(t);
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
        if (magic != 0x524E504Du || version < 1 || version > 2) {
            error = "not a netplay recording";
            return false;
        }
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
        if (std::fread(buf, 1, 4, play) != 4) {
            end_match(END_LEFT, "the recording ends here");
            out = local;
            return Result::Ended;
        }
        Reader head4(buf, 4);
        uint32_t f = head4.u32();
        if (f == NO_FRAME || std::fread(buf + 4, 1, sizeof buf - 4, play) != sizeof buf - 4) {
            end_match(END_LEFT, f == NO_FRAME ? "the recording restarted here" : "the recording ends here");
            out = local;
            return Result::Ended;
        }
        Reader r(buf + 4, sizeof buf - 4);
        Inputs in = read_inputs(r);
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

int Session::seat() const { return s_->seat; }
int Session::seats() const { return s_->seats; }
int Session::delay() const { return int(s_->delay); }
float Session::play_aspect() const { return s_->play_aspect; }
uint32_t Session::frame_number() const { return s_->played; }
const std::string& Session::error() const { return s_->error; }
const Stats& Session::stats() const { return s_->stats; }
const std::vector<std::string>& Session::refusal() const { return s_->refusal; }
int Session::port_seat(int port) const {
    return port >= 0 && port < PORTS && s_->pmap[port] ? (s_->pmap[port] - 1) / 4 : -1;
}
uint16_t Session::local_port() const { return s_->sock.is_open() ? s_->sock.local_addr().port : 0; }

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
    if (number(env("MPNET_DUMP_AT"), n)) c.dump_at = uint32_t(n);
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
    if (number(env("MPNET_GIVE_UP"), n) && n > 0) c.give_up_ms = uint32_t(n * 1000);
    if (env("MPNET_NO_REPAIR") == "1") c.repair = false;
    c.port_map = env("MPNET_PORTS");
    c.log_dir = env("MPNET_LOG");
    c.record = env("MPNET_RECORD");
    c.lag_log = env("MPNET_LAG");
    return c;
}

}  // namespace netplay
