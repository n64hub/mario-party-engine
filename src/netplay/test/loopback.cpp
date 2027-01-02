// Two copies of a made-up game, each a netplay::Session on its own thread, over UDP on this machine: the core's
// check, without a game. A copy's "game" is RDRAM it changes each frame from the agreed inputs only, plus a range
// each copy fills with its own noise (listed in the noise list). Checks:
//   pads      every agreed frame is the same on both copies, carries each seat's pads its own delay late, ORs facts
//   loss      the same with a fifth of the datagrams dropped each way
//   repair    a byte planted on one copy is found, and repair puts it back
//   restart   with repair off, the planted byte restarts the match from the turn save, on both copies
//   refused   a copy with another ROM is refused, with the line that says so
//   replay    the recording of a match plays back with every frame's fingerprint the same
//   aspect    copies with windows of three shapes play by the widest, and so does the match's replay
//   takeover  a third program that knows the room's key sends both copies every kind of packet as the other seat,
//             from its own address, from before the start: nobody's seat moves to it, and the match plays on unharmed
//   back      copies that vanish with no goodbye (a guest's, two guests', the host's) come back into their seats, and
//             every copy plays the match again from the start or the last turn save, the same frames on each
//   backloss  the same with a fifth of the datagrams dropped each way
//   backeve   a program with the room's key but no seat's secret gets no seat, while somebody is gone nor after
//   gone      nobody comes back: the match ends on every copy after the wait, or when the host stops it, and says who
//   leaves    a program closed by its player says so: the others don't wait for it; and who comes back to a match that
//             is over hears that at once
//   backdiff  a difference no repair mends, once a turn is saved: every copy starts the match again from that save
//   place     a difference while a copy is at another place in its code, which no repair mends: every copy starts the
//             match again from the turn's save, or with none the match ends; at the same place it is repaired
//   backloop  a copy that closes in the same turn each time: the match ends rather than go back for ever
//
// Run with no arguments for all of them, or name some. Exit code 0 when all pass.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "../netplay.h"
#include "../places.h"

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

constexpr uint32_t RDRAM = 2 * 1024 * 1024;
constexpr uint32_t NOISE_AT = 0x8000, NOISE_END = 0x8400;

uint32_t pad_of(int seat, uint32_t t) {
    uint32_t x = (uint32_t(seat) + 1) * 0x9E3779B1u ^ t * 0x85EBCA6Bu;
    x ^= x >> 15;
    return x & 0xFFFF7F7Fu;
}

// The made-up game's frame: changes RDRAM from the agreed inputs only, plus this copy's own noise.
void play(std::vector<uint8_t>& ram, const Inputs& a, std::mt19937& own) {
    uint32_t state;
    std::memcpy(&state, ram.data() + 0x100, 4);
    for (int p = 0; p < PORTS; p++) {
        state = state * 31 + a.pads[p][0] + a.err[p] + a.facts;
    }
    std::memcpy(ram.data() + 0x100, &state, 4);
    uint32_t at = 0x1000 + (state % 0x3000) * 4;
    std::memcpy(ram.data() + at, &state, 4);
    uint32_t c;
    std::memcpy(&c, ram.data() + 0x104, 4);
    c++;
    std::memcpy(ram.data() + 0x104, &c, 4);
    for (uint32_t i = NOISE_AT; i < NOISE_END; i += 4) {
        uint32_t r = own();
        std::memcpy(ram.data() + i, &r, 4);
    }
}

GameSet identity(const std::string& rom) {
    GameSet s;
    GameItem prog;
    prog.kind = ItemKind::Program;
    prog.version = "1.0.0";
    s.push_back(prog);
    GameItem r;
    r.kind = ItemKind::Rom;
    for (size_t i = 0; i < rom.size() && i < r.code.size(); i++) {
        r.code[i] = uint8_t(rom[i]);
    }
    s.push_back(r);
    GameItem opt;
    opt.kind = ItemKind::Option;
    opt.id = "board_movement";
    opt.version = rom == "host" ? "fast" : "normal";
    s.push_back(opt);
    return s;
}

// The match's copies whose own frames aren't over (the tests play one match at a time).
std::atomic<int> playing{0};

struct Copy {
    int seat = 0;
    Config cfg;
    std::string rom = "same";
    bool restartable = false;
    uint32_t frames = 400;
    uint32_t ram_size = RDRAM;  // the game memory the checker covers
    std::function<bool(UdpSocket&, const uint8_t*, size_t)> drop;
    UdpSocket sock;
    // results
    bool connected = false;
    std::string error;
    std::vector<std::string> refusal;
    std::vector<Inputs> agreed;  // of the last match
    std::vector<uint64_t> sums;
    std::vector<uint8_t> ram, ram_at_end;  // ram_at_end: after `frames` frames
    Stats stats;
    int restarts_seen = 0;
    std::vector<uint8_t> restarted_from;
    std::vector<std::pair<std::string, std::string>> options;
    std::vector<uint8_t> save_used;
    int delay = 0;                       // right after connect: the start delay
    std::vector<uint32_t> sent_pads, sent_facts;  // a frame each: what this copy reported
    std::vector<int> delays;              // a frame each: its delay right after the frame
    float aspect = 0.0f;       // this copy's window shape (0: none)
    float play_aspect = -1.0f; // the one the match played by

    void run() {
        ram.assign(ram_size, 0);
        std::mt19937 own(1234u + uint32_t(seat) * 77u);
        Game g;
        g.id = "loopback";
        g.rdram_size = ram_size;
        g.noise.push_back(NoiseRange{Range{NOISE_AT, NOISE_END}, -1, "each copy's own noise"});
        g.identity = [this] { return identity(rom); };
        g.apply_options = [this](const std::vector<std::pair<std::string, std::string>>& o) { options = o; };
        g.save = [] { return std::vector<uint8_t>{'s', 'a', 'v', 'e'}; };
        g.use_save = [this](const std::vector<uint8_t>& s) { save_used = s; };
        if (aspect > 0.0f) {
            g.window_aspect = [this] { return aspect; };
        }
        if (restartable) {
            g.turn_save = [] { return std::vector<uint8_t>{'t', 'u', 'r', 'n'}; };
            g.restart = [this](const std::vector<uint8_t>& s) {
                restarts_seen++;
                restarted_from = s;
                std::fill(ram.begin(), ram.end(), 0);
                std::memcpy(ram.data() + 0x200, s.data(), s.size());
                agreed.clear();
                sent_pads.clear();
                sent_facts.clear();
                delays.clear();
            };
        }
        Session s(g, cfg);
        if (sock.is_open()) {
            s.use_socket(std::move(sock), drop);
        }
        connected = s.connect();
        error = s.error();
        refusal = s.refusal();
        delay = s.delay();
        play_aspect = s.play_aspect();
        if (!connected) {
            return;
        }
        playing++;  // before its first report: no other copy gets through its frames without that
        for (uint32_t k = 0; k < frames; k++) {
            Inputs local;
            local.pads[0][0] = pad_of(seat, s.frame_number());
            local.pads[0][1] = local.pads[0][0];
            local.facts = (s.frame_number() % 7 == 0) ? (1u << seat) : 0;
            Inputs a;
            Result r = s.frame(ram.data(), local, a);
            if (r == Result::Ended) {
                error = s.error();
                break;
            }
            if (r == Result::Restarted) {
                continue;
            }
            agreed.push_back(a);
            sent_pads.push_back(local.pads[0][0]);
            sent_facts.push_back(local.facts);
            delays.push_back(s.delay());
            play(ram, a, own);
        }
        stats = s.stats();
        ram_at_end = ram;
        // a copy that stops first must not end the others' last frames, however slow they are: play on until they
        // have them
        playing--;
        while (playing > 0) {
            Inputs a, local;
            if (s.frame(ram.data(), local, a) != Result::Playing) {
                break;
            }
            play(ram, a, own);
        }
        s.leave();
    }
};

Config host_cfg(int seats = 2) {
    Config c;
    c.role = Role::Host;
    c.seats = seats;
    c.delay = 3;
    c.key = 0xC0FFEE;
    c.give_up_ms = 5000;
    return c;
}

Config guest_cfg(uint16_t port) {
    Config c;
    c.role = Role::Join;
    parse_addr("127.0.0.1:" + std::to_string(port), c.host);
    c.key = 0xC0FFEE;
    c.give_up_ms = 5000;
    return c;
}

void run_pair(Copy& h, Copy& g) {
    h.seat = 0;
    g.seat = 1;
    if (!h.sock.open(0)) {
        std::printf("  can't open a UDP socket\n");
        failures++;
        return;
    }
    g.cfg = guest_cfg(h.sock.local_addr().port);
    if (g.drop) {
        g.sock.open(0);
    }
    std::thread a([&] { h.run(); });
    std::thread b([&] { g.run(); });
    a.join();
    b.join();
}

bool same_ram(const Copy& a, const Copy& b) {
    if (a.ram_at_end.size() != a.ram_size || b.ram_at_end.size() != b.ram_size || a.ram_size != b.ram_size) {
        return false;
    }
    for (uint32_t i = 0; i < a.ram_size; i++) {
        if ((i < NOISE_AT || i >= NOISE_END) && a.ram_at_end[i] != b.ram_at_end[i]) {
            std::printf("  RDRAM differs first at 0x%08X\n", 0x80000000u + i);
            return false;
        }
    }
    return true;
}

// A copy's reports by the frame they are for: the start reports below its start delay, then each frame's own at the
// frame + its delay then; a delay that went up repeats the report before for the frames between, one that went down
// left a report out (one the same as the last).
struct Report {
    uint32_t pad = 0, facts = 0xFFFFFFFFu;
    bool start = true;
};
std::vector<Report> reports_of(const Copy& c) {
    std::vector<Report> w(size_t(std::max(c.delay, 0)));
    for (size_t k = 0; k < c.delays.size(); k++) {
        size_t target = k + size_t(c.delays[k]);
        if (target < w.size()) {
            continue;
        }
        Report last = w.empty() ? Report{} : w.back();
        while (w.size() < target) {
            w.push_back(last);
        }
        w.push_back(Report{c.sent_pads[k], c.sent_facts[k], false});
    }
    return w;
}

void check_frames(const Copy& h, const Copy& g) {
    size_t n = std::min(h.agreed.size(), g.agreed.size());
    CHECK(n >= 300, "only %zu frames played (%s / %s)", n, h.error.c_str(), g.error.c_str());
    std::vector<Report> want[2] = {reports_of(h), reports_of(g)};
    int bad = 0;
    for (size_t t = 0; t < n && bad < 5; t++) {
        const Inputs& a = h.agreed[t];
        if (!(a == g.agreed[t])) {
            std::printf("  frame %zu: the copies' agreed inputs differ\n", t);
            bad++;
            continue;
        }
        if (t >= want[0].size() || t >= want[1].size()) {
            continue;  // the last frames: reported by the frames after the ones kept
        }
        uint32_t facts = 0;
        for (int s = 0; s < 2; s++) {
            const Report& r = want[s][t];
            facts |= r.facts;
            if (a.pads[s][0] != r.pad) {
                std::printf("  frame %zu: port %d has 0x%08X, not seat %d's report 0x%08X%s\n", t, s, a.pads[s][0], s,
                            r.pad, r.start ? " (a start report)" : "");
                bad++;
            }
        }
        bool started = !want[0][t].start && !want[1][t].start;
        if (a.facts != facts ||
            (started && (a.err[2] != NO_CONTROLLER || a.err[3] != NO_CONTROLLER || a.err[0] || a.err[1]))) {
            std::printf("  frame %zu: facts 0x%X (want 0x%X) or a port's error is wrong\n", t, a.facts, facts);
            bad++;
        }
    }
    CHECK(bad == 0, "the agreed frames are wrong");
    for (const Copy* c : {&h, &g}) {
        int least = std::max(1, c->cfg.delay);
        int low = c->delays.empty() ? least : *std::min_element(c->delays.begin(), c->delays.end());
        CHECK(c->delay >= least && low >= least, "seat %d: start delay %d, least %d, below its floor %d", c->seat,
              c->delay, low, least);
    }
}

void test_pads() {
    Copy h, g;
    h.cfg = host_cfg();
    run_pair(h, g);
    CHECK(h.connected && g.connected, "host: %s; guest: %s", h.error.c_str(), g.error.c_str());
    CHECK(h.delay == 3 && g.delay == 3, "start delay %d / %d (the host's floor is everyone's start)", h.delay, g.delay);
    check_frames(h, g);
    CHECK(h.stats.mismatches == 0, "%u frames differed, first %u", h.stats.mismatches, h.stats.first_difference);
    CHECK(same_ram(h, g), "the copies' RDRAM differs");
    CHECK(g.save_used == std::vector<uint8_t>({'s', 'a', 'v', 'e'}) && h.save_used == g.save_used,
          "the guest didn't take the host's save");
    CHECK(g.options.size() == 1 && g.options[0].second == "normal", "the host's options didn't come");
    CHECK(h.options == g.options, "the host doesn't play by the options it sent");
}

void test_ping_delay() {
    Copy h, g;
    h.cfg = host_cfg();
    h.cfg.delay = 0;  // from the ping: 1 on one machine, and it stays there
    h.frames = g.frames = 100;
    run_pair(h, g);
    CHECK(h.connected && g.connected, "host: %s; guest: %s", h.error.c_str(), g.error.c_str());
    CHECK(h.delay == 1 && g.delay == 1, "start delay %d / %d", h.delay, g.delay);
    int most = 0;
    for (const Copy* c : {&h, &g}) {
        for (int d : c->delays) {
            most = std::max(most, d);
        }
    }
    // these copies play unpaced (a frame as soon as the last is in), so a frame or two more is fair; the delays of
    // paced players are emu.py's business (its lag suite)
    CHECK(most <= 4, "the delay went up to %d on one machine", most);
}

void test_loss() {
    Copy h, g;
    h.cfg = host_cfg();
    std::mt19937 r1(7), r2(9);
    std::atomic<int> dropped{0};
    h.drop = [&](UdpSocket&, const uint8_t*, size_t) {
        bool d = r1() % 5 == 0;
        dropped += d;
        return d;
    };
    g.drop = [&](UdpSocket&, const uint8_t*, size_t) {
        bool d = r2() % 5 == 0;
        dropped += d;
        return d;
    };
    run_pair(h, g);
    CHECK(h.connected && g.connected, "host: %s; guest: %s", h.error.c_str(), g.error.c_str());
    check_frames(h, g);
    CHECK(same_ram(h, g), "the copies' RDRAM differs");
    std::printf("  (%d datagrams dropped)\n", dropped.load());
}

void test_repair_planted(const std::string& logs) {
    Copy h, g;
    h.cfg = host_cfg();
    h.cfg.log_dir = logs;
    h.frames = g.frames = 500;
    h.seat = 0;
    g.seat = 1;
    if (!h.sock.open(0)) {
        failures++;
        return;
    }
    g.cfg = guest_cfg(h.sock.local_addr().port);
    g.cfg.break_at = 100;
    g.cfg.log_dir = logs;
    std::thread a([&] { h.run(); });
    std::thread b([&] { g.run(); });
    a.join();
    b.join();
    CHECK(h.connected && g.connected, "host: %s; guest: %s", h.error.c_str(), g.error.c_str());
    CHECK(h.stats.mismatches > 0 && h.stats.first_difference == 100, "the difference at frame 100 wasn't found "
          "(%u mismatches, first %u)", h.stats.mismatches, h.stats.first_difference);
    CHECK(g.stats.repairs_ok == 1 && h.stats.repairs_ok == 1, "repairs that took: host %u, guest %u",
          h.stats.repairs_ok, g.stats.repairs_ok);
    CHECK(g.stats.repair_bytes == 256, "the repair moved %u bytes, not one piece", g.stats.repair_bytes);
    CHECK(same_ram(h, g), "the copies' RDRAM still differs");
    CHECK(h.agreed.size() >= 450, "only %zu frames", h.agreed.size());
    bool dump = std::filesystem::exists(logs + "/autopsy-f100-seat0.bin") ||
                std::filesystem::exists(logs + "/autopsy-f101-seat0.bin");
    for (auto& e : std::filesystem::directory_iterator(logs)) {
        dump = dump || e.path().filename().string().rfind("autopsy-", 0) == 0;
    }
    CHECK(dump, "no RDRAM was saved at the difference");
}

// A game whose memory runs past the 8 MB (a recomp's patches keep state there: Hooks::patch_state): a difference
// planted past it is found, and the repair, whose area hashes then take three RSYNCs, mends it for good.
void test_repair_past_8mb(const std::string& logs) {
    Copy h, g;
    h.cfg = host_cfg();
    h.cfg.log_dir = logs;
    h.frames = g.frames = 300;
    h.ram_size = g.ram_size = RDRAM_8MB + BUCKET_SIZE;
    h.seat = 0;
    g.seat = 1;
    if (!h.sock.open(0)) {
        failures++;
        return;
    }
    g.cfg = guest_cfg(h.sock.local_addr().port);
    g.cfg.break_at = 100;
    g.cfg.break_offset = RDRAM_8MB + 0x1100;
    g.cfg.log_dir = logs;
    std::thread a([&] { h.run(); });
    std::thread b([&] { g.run(); });
    a.join();
    b.join();
    CHECK(h.connected && g.connected, "host: %s; guest: %s", h.error.c_str(), g.error.c_str());
    CHECK(h.stats.mismatches > 0 && h.stats.first_difference == 100, "the difference at frame 100 wasn't found "
          "(%u mismatches, first %u)", h.stats.mismatches, h.stats.first_difference);
    CHECK(g.stats.repairs == 1 && g.stats.repairs_ok == 1, "repairs: %u, %u took", g.stats.repairs,
          g.stats.repairs_ok);
    CHECK(g.stats.repair_bytes == 256, "the repair moved %u bytes, not one piece", g.stats.repair_bytes);
    CHECK(same_ram(h, g), "the copies' memory still differs");
}

void test_restart() {
    Copy h, g;
    h.cfg = host_cfg();
    h.cfg.repair = false;
    h.restartable = g.restartable = true;
    h.frames = g.frames = 400;
    h.seat = 0;
    g.seat = 1;
    if (!h.sock.open(0)) {
        failures++;
        return;
    }
    g.cfg = guest_cfg(h.sock.local_addr().port);
    g.cfg.break_at = 100;
    std::thread a([&] { h.run(); });
    std::thread b([&] { g.run(); });
    a.join();
    b.join();
    CHECK(h.connected && g.connected, "host: %s; guest: %s", h.error.c_str(), g.error.c_str());
    CHECK(h.restarts_seen == 1 && g.restarts_seen == 1, "restarts: host %d, guest %d", h.restarts_seen,
          g.restarts_seen);
    CHECK(g.restarted_from == std::vector<uint8_t>({'t', 'u', 'r', 'n'}), "the guest didn't restart from the turn save");
    CHECK(h.stats.restarts == 1 && g.stats.restarts == 1, "restarts counted: host %u, guest %u", h.stats.restarts,
          g.stats.restarts);
    // the new match's frames (the planted byte is planted in the first match only)
    size_t n = std::min(h.agreed.size(), g.agreed.size());
    bool same = n > 50;
    for (size_t t = 0; t < n; t++) {
        same = same && h.agreed[t] == g.agreed[t];
    }
    CHECK(same, "after the restart the copies' agreed frames differ (%zu frames)", n);
}

void test_refused() {
    Copy h, g;
    h.cfg = host_cfg();
    h.cfg.give_up_ms = 700;  // the host gives up waiting for an accepted player after 3x this
    g.rom = "another";
    run_pair(h, g);
    CHECK(!g.connected, "a guest with another ROM joined");
    bool says = false;
    for (auto& l : g.refusal) {
        std::printf("  refused: %s\n", l.c_str());
        says = says || l.find("ROM") != std::string::npos;
    }
    CHECK(says, "the refusal doesn't say the ROM differs (%zu lines)", g.refusal.size());
    CHECK(!h.connected, "the host started without the player");
    CHECK(!h.refusal.empty(), "the host doesn't list why it refused");
}

void test_replay(const std::string& logs) {
    std::string file = logs + "/match.mpnr";
    Copy h, g;
    h.cfg = host_cfg();
    h.cfg.record = file;
    h.frames = g.frames = 200;
    run_pair(h, g);
    CHECK(h.connected && g.connected, "host: %s; guest: %s", h.error.c_str(), g.error.c_str());
    Copy r;
    r.cfg.role = Role::Replay;
    r.cfg.replay = file;
    r.frames = 150;
    r.run();
    CHECK(r.connected, "replay: %s", r.error.c_str());
    CHECK(r.agreed.size() == 150, "replayed %zu frames", r.agreed.size());
    CHECK(r.save_used == h.save_used && !r.save_used.empty(), "the replay didn't start from the match's save");
    CHECK(r.stats.mismatches == 0, "the replay differs from the recording at frame %u", r.stats.first_difference);
    bool same = r.agreed.size() <= h.agreed.size();
    for (size_t t = 0; same && t < r.agreed.size(); t++) {
        same = r.agreed[t] == h.agreed[t];
    }
    CHECK(same, "the replay's frames aren't the match's");
}

// Three copies with windows of 4:3, 21:9 and 16:9 all play by the widest, the very same float, and a replay of the
// match by the recording's; copies that give no shape play by none (0).
void test_aspect(const std::string& logs) {
    std::string file = logs + "/aspect.mpnr";
    Copy c[3];
    const float shapes[3] = {4.0f / 3.0f, 64.0f / 27.0f, 16.0f / 9.0f};
    c[0].cfg = host_cfg(3);
    c[0].cfg.record = file;
    if (!c[0].sock.open(0)) {
        failures++;
        return;
    }
    for (int i = 0; i < 3; i++) {
        c[i].seat = i;
        c[i].aspect = shapes[i];
        c[i].frames = 120;
        if (i) {
            c[i].cfg = guest_cfg(c[0].sock.local_addr().port);
        }
    }
    std::thread t[3];
    for (int i = 0; i < 3; i++) {
        t[i] = std::thread([&c, i] { c[i].run(); });
    }
    for (auto& x : t) {
        x.join();
    }
    for (int i = 0; i < 3; i++) {
        CHECK(c[i].connected, "copy %d: %s", i, c[i].error.c_str());
        CHECK(std::memcmp(&c[i].play_aspect, &shapes[1], 4) == 0, "copy %d plays by %.6f, not 21:9's %.6f", i,
              c[i].play_aspect, shapes[1]);
    }
    Copy r;
    r.cfg.role = Role::Replay;
    r.cfg.replay = file;
    r.frames = 60;
    r.run();
    CHECK(r.connected, "replay: %s", r.error.c_str());
    CHECK(std::memcmp(&r.play_aspect, &shapes[1], 4) == 0, "the replay plays by %.6f", r.play_aspect);

    Copy h, g;
    h.cfg = host_cfg();
    h.frames = g.frames = 60;
    run_pair(h, g);
    CHECK(h.play_aspect == 0.0f && g.play_aspect == 0.0f, "with no shapes given: %.4f / %.4f", h.play_aspect,
          g.play_aspect);
}

// The core's packet head by hand (session.cpp): u32 'MPNP', u8 version 7, u8 type, u8 seat, u8 0, u64 key, u32 gen.
// (The core drops another version's packets unread: a forged one must have the core's own to test anything.)
std::vector<uint8_t> forged(uint8_t type, uint8_t seat, uint64_t key, uint32_t gen) {
    std::vector<uint8_t> p = {'M', 'P', 'N', 'P', 7, type, seat, 0};
    for (int i = 0; i < 8; i++) p.push_back(uint8_t(key >> (8 * i)));
    for (int i = 0; i < 4; i++) p.push_back(uint8_t(gen >> (8 * i)));
    p.resize(p.size() + 64, 0);  // a body of zeros: a BYE's text, a frame of nothing
    return p;
}

void test_takeover() {
    Copy h, g;
    h.cfg = host_cfg();
    h.seat = 0;
    g.seat = 1;
    g.drop = [](UdpSocket&, const uint8_t*, size_t) { return false; };
    CHECK(h.sock.open(0) && g.sock.open(0), "sockets");
    g.cfg = guest_cfg(h.sock.local_addr().port);
    Addr to_host{0x7F000001u, h.sock.local_addr().port}, to_guest{0x7F000001u, g.sock.local_addr().port};
    std::atomic<bool> over{false};
    std::atomic<int> sent{0};
    // Seat 1 is the guest's address, as a room's match has it (Config::seat_addr): Eve's HELLOs, from before the start
    // on, get no seat. (A match with no seat_addr, MPNET_JOIN's, gives a seat to the first HELLO with the key.)
    h.cfg.seat_addr[1] = to_guest;
    std::thread eve([&] {
        UdpSocket e;
        e.open(0);
        while (!over) {
            for (uint8_t type = 1; type <= 13; type++) {  // HELLO to AGAIN
                for (uint32_t gen = 0; gen < 3; gen++) {
                    for (uint64_t key : {uint64_t(0xC0FFEE), uint64_t(0)}) {
                        auto p = forged(type, 1, key, gen);  // as the guest, to the host
                        e.send_to(to_host, p.data(), p.size());
                        p = forged(type, 0, key, gen);  // as the host, to the guest
                        e.send_to(to_guest, p.data(), p.size());
                        sent += 2;
                    }
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    });
    std::thread a([&] { h.run(); });
    std::thread b([&] { g.run(); });
    a.join();
    b.join();
    over = true;
    eve.join();
    CHECK(h.connected && g.connected, "host: %s; guest: %s", h.error.c_str(), g.error.c_str());
    CHECK(h.agreed.size() == h.frames && g.agreed.size() == g.frames, "played %zu / %zu of %u frames (%s / %s)",
          h.agreed.size(), g.agreed.size(), h.frames, h.error.c_str(), g.error.c_str());
    check_frames(h, g);
    CHECK(same_ram(h, g), "the copies' RDRAM differs");
    std::printf("  (%d forged datagrams)\n", sent.load());
}

// Four players on this machine: every guest links straight to the other two (PEER), and every copy plays the same
// frames from the same reports. Forged PEERs (the room's key, the seat's own, another pair's way) are dropped: had one
// been taken, its sender's address would be where that guest's reports go, and the link to the real one would stall.
void test_links() {
    Copy c[4];
    c[0].cfg = host_cfg(4);
    if (!c[0].sock.open(0)) {
        failures++;
        return;
    }
    for (int i = 0; i < 4; i++) {
        c[i].seat = i;
        if (i) {
            c[i].cfg = guest_cfg(c[0].sock.local_addr().port);
            c[i].cfg.want_seat = i;
            c[i].drop = [](UdpSocket&, const uint8_t*, size_t) { return false; };
            CHECK(c[i].sock.open(0), "socket %d", i);
        }
    }
    uint16_t port[4];
    for (int i = 0; i < 4; i++) port[i] = c[i].sock.local_addr().port;
    std::atomic<bool> over{false};
    std::thread eve([&] {
        UdpSocket e;
        e.open(0);
        while (!over) {
            for (int to = 1; to < 4; to++) {
                for (int as = 0; as < 5; as++) {
                    for (uint32_t gen = 0; gen < 2; gen++) {
                        for (uint64_t key : {uint64_t(0xC0FFEE), uint64_t(0)}) {
                            auto p = forged(12, uint8_t(as), key, gen);
                            e.send_to(Addr{0x7F000001u, port[to]}, p.data(), p.size());
                        }
                    }
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    });
    std::thread t[4];
    for (int i = 0; i < 4; i++) {
        t[i] = std::thread([&c, i] { c[i].run(); });
    }
    for (auto& x : t) {
        x.join();
    }
    over = true;
    eve.join();
    for (int i = 0; i < 4; i++) {
        CHECK(c[i].connected && c[i].agreed.size() == c[i].frames, "copy %d played %zu of %u frames: %s", i,
              c[i].agreed.size(), c[i].frames, c[i].error.c_str());
    }
    for (int i = 1; i < 4; i++) {
        uint32_t want = 0xEu & ~(1u << i);
        CHECK(c[i].stats.linked == want, "seat %d linked straight to 0x%X, not 0x%X", i, c[i].stats.linked, want);
        size_t n = std::min(c[0].agreed.size(), c[i].agreed.size()), differ = n;
        for (size_t f = 0; f < n && differ == n; f++) {
            if (!(c[0].agreed[f] == c[i].agreed[f])) differ = f;
        }
        CHECK(differ == n, "seat %d's agreed frame %zu differs from the host's", i, differ);
        CHECK(same_ram(c[0], c[i]), "seat %d's RDRAM differs from the host's", i);
    }
}

// The noise list's lines: the reason after the addresses, or as a comment; a range with no reason is refused.
void test_noise_list() {
    std::vector<NoiseRange> out;
    std::string error;
    bool ok = parse_noise("# a list\n80100000 80100100 pad buffer\n0x80200000 0x80200010  # audio state\n"
                          "80300000 80300004 when=3 only in a minigame\n\n",
                          out, error);
    CHECK(ok && out.size() == 3, "%s (%zu ranges)", error.c_str(), out.size());
    if (ok && out.size() == 3) {
        CHECK(out[0].range.start == 0x100000 && out[0].range.end == 0x100100 && out[0].reason == "pad buffer",
              "line 1: %x-%x '%s'", out[0].range.start, out[0].range.end, out[0].reason.c_str());
        CHECK(out[1].reason == "audio state", "line 2's reason is '%s'", out[1].reason.c_str());
        CHECK(out[2].when == 3 && out[2].reason == "only in a minigame", "line 3: when %d '%s'", out[2].when,
              out[2].reason.c_str());
    }
    out.clear();
    CHECK(!parse_noise("80100000 80100100\n", out, error), "a range with no reason was taken");
    CHECK(!parse_noise("80100100 80100000 backwards\n", out, error), "a backwards range was taken");

    // A game's own list may end a range on a halfword (MP2's ring places, 0x800D8180-0x800D8186): the mask leaves
    // out the whole word, so the half the range names, held at the host's bytes 0x186..0x187, is not hashed.
    std::vector<uint8_t> a(BUCKET_SIZE), b(BUCKET_SIZE);
    b[0x186] = 1;  // the N64's halfword at 0x184 (word 0x184, host order)
    Mask mask;
    mask.build({NoiseRange{Range{0x180, 0x186}, -1, "a halfword-ended range"}}, 0, {}, BUCKET_SIZE);
    CHECK(mask.ranges().size() == 1 && mask.ranges()[0].end == 0x188, "the range wasn't made whole words");
    CHECK(mask.bucket(a.data(), 0) == mask.bucket(b.data(), 0), "a byte inside the range's last word was hashed");
}

// A save with a program's own bytes after it (mp_netplay::set_extra_save) comes apart into the same two; a save without
// the mark, or with a size past its start, is the game's alone.
void test_extra_save() {
    std::vector<uint8_t> game = {1, 2, 3, 4, 5, 6, 7, 8}, extra = {'r', 'e', 'c', 'o', 'r', 'd', 's'};
    std::vector<uint8_t> g, e;
    split_save(join_save(game, extra), g, e);
    CHECK(g == game && e == extra, "came apart as %zu and %zu bytes", g.size(), e.size());
    split_save(join_save(game, {}), g, e);
    CHECK(g == game && e.empty(), "with no extra bytes: %zu and %zu bytes", g.size(), e.size());
    split_save(join_save({}, extra), g, e);
    CHECK(g.empty() && e == extra, "with no game save: %zu and %zu bytes", g.size(), e.size());
    split_save(game, g, e);
    CHECK(g == game && e.empty(), "a plain save was taken apart");
    std::vector<uint8_t> wrong = join_save(game, extra);
    wrong[wrong.size() - 8] = 0xFF;  // a size past the start
    split_save(wrong, g, e);
    CHECK(g == wrong && e.empty(), "a save with a wrong size was taken apart");
    // and a match's party after both, with and without a program's own bytes
    std::vector<uint8_t> party = {'p', 'a', 'r', 't', 'y'}, rest, p;
    split_party(join_party(join_save(game, extra), party), rest, p);
    CHECK(rest == join_save(game, extra) && p == party, "the party came apart as %zu and %zu bytes", rest.size(),
          p.size());
    split_party(join_save(game, extra), rest, p);
    CHECK(rest == join_save(game, extra) && p.empty(), "a save without a party had %zu bytes of one", p.size());
    // what the turn adds to its party goes over the same bytes, and nothing else; not past its end, nor without one
    std::vector<uint8_t> turn = join_party(game, party), plain = game;
    CHECK(add_to_party(turn, 3, {'k', 's'}), "two bytes were not added to the party");
    split_party(turn, rest, p);
    CHECK(rest == game && p == std::vector<uint8_t>({'p', 'a', 'r', 'k', 's'}), "added to the party: wrong bytes");
    CHECK(!add_to_party(turn, 3, {'k', 's'}), "the same bytes counted as a change");
    CHECK(!add_to_party(turn, 4, {'x', 'y'}) && !add_to_party(turn, 9, {'x'}) && turn == join_party(game, p),
          "bytes past the party's end were added");
    CHECK(!add_to_party(plain, 0, {'x'}) && plain == game, "bytes were added to a save without a party");
}

}  // namespace

// A player whose copy can close with no goodbye, as a crash does, and come back `away` ms later in a new one with the
// Config it kept (Session::again), as online play's record of the match does. The host's game saves the party at
// frame save_at of each match.
struct Player {
    int seat = 0;
    Config cfg;
    uint32_t frames = 300;
    std::vector<uint32_t> closes;  // the frame it closes at, in its first match, its second...
    int64_t away = 300;
    bool comes_back = true;
    bool stops_waiting = false;    // the host's player presses Stop waiting as soon as it is there
    uint32_t quits_at = 0xFFFFFFFFu;  // the player closes the program at this frame of the first match
    int stays = 0;                 // seconds its program stays open once the match is over
    uint32_t save_at = 100;
    double loss = 0;
    std::function<Game::Outside(uint32_t)> outside;  // the state it says it has outside its memory, by frame
    std::vector<Game::Outside::Process> registers;   // what a repair brought of it
    // results
    uint32_t repaired = 0;         // the repairs that took, in its last match
    int matches = 0;               // it was connected in
    bool finished = false, went_on = false;
    std::string error;
    std::vector<Inputs> agreed;    // of its last match
    std::vector<uint8_t> ram;
    std::atomic<uint32_t> waited_for{0};
    std::atomic<uint16_t> port{0};

    void run(std::atomic<int>& left) {
        std::mt19937 own(4321u + uint32_t(seat) * 77u);
        std::mt19937 dice(99u + uint32_t(seat));
        size_t closed = 0;
        UdpSocket kept;  // the last session's, when it goes on in the same program
        std::atomic<bool> quits{false};
        while (true) {
            ram.assign(RDRAM, 0);
            agreed.clear();
            Game g;
            g.id = "loopback";
            g.rdram_size = RDRAM;
            g.noise.push_back(NoiseRange{Range{NOISE_AT, NOISE_END}, -1, "each copy's own noise"});
            g.identity = [] { return identity("same"); };
            g.save = [this] { return cfg.go_on ? std::vector<uint8_t>{'t', 'u', 'r', 'n'} : std::vector<uint8_t>{'s', 'a', 'v', 'e'}; };
            g.use_save = [this](const std::vector<uint8_t>& s) { std::memcpy(ram.data() + 0x200, s.data(), s.size()); };
            g.waiting = [this](const Waiting& w) {
                waited_for |= w.who;
                return stops_waiting;
            };
            g.quitting = [&quits] { return quits.load(); };
            std::unique_ptr<Session> held;
            if (outside) g.outside = [this, &held] { return outside(held->frame_number()); };
            g.use_registers = [this](const std::vector<Game::Outside::Process>& p) { registers = p; };
            held = std::make_unique<Session>(g, cfg);  // gone before the next one, so its port is free
            Session& s = *held;
            UdpSocket sock = std::move(kept);
            for (int tries = 0; tries < 100 && !sock.is_open() && !sock.open(cfg.port); tries++) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
            port = sock.local_addr().port;
            s.use_socket(std::move(sock), loss <= 0 ? std::function<bool(UdpSocket&, const uint8_t*, size_t)>{}
                                                    : [this, &dice](UdpSocket&, const uint8_t*, size_t) {
                                                          return dice() % 1000 < uint32_t(loss * 1000);
                                                      });
            if (!s.connect()) {
                error = s.error();
                left--;
                return;
            }
            matches++;
            went_on = s.go_on();
            uint32_t close_at = closed < closes.size() ? closes[closed] : 0xFFFFFFFFu;
            bool counted = false, close = false;
            Result r = Result::Playing;
            while (true) {
                uint32_t t = s.frame_number();
                if (t == quits_at) {
                    quits = true;
                    std::this_thread::sleep_for(std::chrono::milliseconds(200));
                    left--;
                    return;
                }
                if (t == close_at) {
                    close = true;
                    break;
                }
                if (t >= frames && !counted) {
                    counted = finished = true;
                    left--;
                }
                if (counted && left <= 0) {
                    return;
                }
                if (seat == 0 && t == save_at) {
                    s.turn_saved();
                }
                Inputs local, a;
                local.pads[0][0] = local.pads[0][1] = pad_of(seat, t);
                r = s.frame(ram.data(), local, a);
                repaired = s.stats().repairs_ok;
                if (r != Result::Playing) {
                    break;
                }
                if (t < frames) {
                    agreed.push_back(a);
                    play(ram, a, own);
                }
            }
            if (r == Result::Ended) {
                error = s.error();
                std::this_thread::sleep_for(std::chrono::seconds(stays));
                if (!counted) left--;
                return;
            }
            Config next = s.again();
            if (close) {
                closed++;
                if (!comes_back) {
                    left--;
                    return;
                }
                if (seat == 0 && next.returns > MAX_RETURNS) {
                    error = "closed too often";
                    left--;
                    return;
                }
            }
            cfg = next;
            if (!close) kept = s.take_socket();
            if (close) {
                held.reset();
                std::this_thread::sleep_for(std::chrono::milliseconds(away));
            }
        }
    }
};

// A port for a host that closes and opens it again: no other room's, and below those the system hands out itself.
uint16_t a_free_port() {
    static std::atomic<uint32_t> next{std::random_device{}() % 10000};
    while (true) {
        UdpSocket s;
        uint16_t port = uint16_t(20000 + next++ % 10000);
        if (s.open(port)) return port;
    }
}

struct Room {
    std::vector<std::unique_ptr<Player>> players;
    explicit Room(int seats) {
        for (int s = 0; s < seats; s++) {
            players.push_back(std::make_unique<Player>());
            Player& p = *players.back();
            p.seat = s;
            p.cfg = s == 0 ? host_cfg(seats) : guest_cfg(0);
            p.cfg.want_seat = s;
            p.cfg.wait_ms = 8000;
        }
        players[0]->cfg.port = a_free_port();
        for (int s = 1; s < seats; s++) players[size_t(s)]->cfg.host = Addr{0x7F000001u, players[0]->cfg.port};
    }
    Player& operator[](int s) { return *players[size_t(s)]; }
    void run() {
        std::atomic<int> left{int(players.size())};
        std::vector<std::thread> threads;
        for (auto& p : players) threads.emplace_back([&left, q = p.get()] { q->run(left); });
        for (auto& t : threads) t.join();
    }
    // every copy played its last match to its end, on the same frames and the same memory
    void check(const char* what, int matches, bool went_on) {
        Player& h = *players[0];
        for (auto& p : players) {
            CHECK(p->finished, "%s: player %d didn't finish (%s)", what, p->seat + 1, p->error.c_str());
            CHECK(p->went_on == went_on, "%s: player %d's match %s the party's save", what, p->seat + 1,
                  p->went_on ? "started on" : "didn't start on");
            CHECK(p->agreed == h.agreed && p->agreed.size() == h.frames, "%s: player %d's frames (%zu)", what,
                  p->seat + 1, p->agreed.size());
            bool same = p->ram.size() == h.ram.size();
            for (uint32_t i = 0; same && i < RDRAM; i++) {
                same = (i >= NOISE_AT && i < NOISE_END) || p->ram[i] == h.ram[i];
            }
            CHECK(same, "%s: player %d's memory differs", what, p->seat + 1);
        }
        CHECK(h.matches == matches, "%s: the host was in %d matches, not %d", what, h.matches, matches);
    }
};

void back(double loss) {
    struct Case {
        const char* name;
        int seats;
        std::vector<std::pair<int, uint32_t>> closes;  // seat, frame
        bool went_on;
    } cases[] = {
        {"a guest's closes in the first turn", 2, {{1, 50}}, false},
        {"a guest's closes after a turn save", 2, {{1, 150}}, true},
        {"one guest's of three", 4, {{2, 150}}, true},
        {"two guests' at once", 4, {{1, 150}, {3, 150}}, true},
        {"two guests', a moment apart", 4, {{1, 150}, {3, 153}}, true},
        {"the host's in the first turn", 2, {{0, 50}}, false},
        {"the host's after a turn save", 2, {{0, 150}}, true},
        {"the host's of four", 4, {{0, 150}}, true},
        {"the host's and a guest's", 4, {{0, 150}, {2, 150}}, true},
    };
    std::vector<std::thread> all;
    for (const Case& c : cases) {
        all.emplace_back([&c, loss] {
            Room room(c.seats);
            for (auto& [seat, frame] : c.closes) room[seat].closes.push_back(frame);
            for (auto& p : room.players) p->loss = loss;
            room.run();
            room.check(c.name, c.closes[0].first == 0 ? 2 : room[0].matches, c.went_on);
            CHECK(room[0].matches >= 2, "%s: the match didn't start again", c.name);
        });
    }
    for (auto& t : all) t.join();
}

void test_back_eve() {
    Room room(2);
    room[1].closes = {150};
    room[1].away = 1000;
    std::atomic<bool> over{false};
    std::thread eve([&] {
        UdpSocket e;
        e.open(0);
        while (!over) {
            for (uint8_t type = 1; type <= 13; type++) {
                for (uint32_t gen : {0u, 16u, 40u}) {
                    for (uint64_t key : {uint64_t(0xC0FFEE), uint64_t(0)}) {
                        auto p = forged(type, 1, key, gen);
                        p[24] = 7;  // a HELLO's number is somebody's
                        // (from before the start she'd take the free seat, as anybody with the key may: Config::seat_addr)
                        if (room[0].matches || type != 1) e.send_to(Addr{0x7F000001u, room[0].cfg.port}, p.data(), p.size());
                        p = forged(type, 0, key, gen);
                        if (room[1].port) e.send_to(Addr{0x7F000001u, room[1].port}, p.data(), p.size());
                    }
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    });
    room.run();
    over = true;
    eve.join();
    room.check("with a stranger at the door", 2, true);
}

void test_gone() {
    Room room(3);
    room[2].closes = {150};
    room[2].comes_back = false;
    for (auto& p : room.players) p->cfg.wait_ms = 3000;
    Room stopped(3);
    stopped[2].closes = {150};
    stopped[2].comes_back = false;
    stopped[0].stops_waiting = true;
    Room no_host(3);
    no_host[0].closes = {150};
    no_host[0].comes_back = false;
    for (auto& p : no_host.players) p->cfg.wait_ms = 3000;
    // back, and gone again for good before the others are in: the ones who wait hear it is over
    Room twice(3);
    twice[1].closes = {150};
    twice[2].closes = {150};
    twice[2].comes_back = false;
    for (auto& p : twice.players) p->cfg.wait_ms = 3000;
    std::thread a([&] { room.run(); }), b([&] { stopped.run(); }), c([&] { no_host.run(); }), d([&] { twice.run(); });
    a.join();
    b.join();
    c.join();
    d.join();
    CHECK(room[0].error == "Player 3 stopped answering", "the host: %s", room[0].error.c_str());
    CHECK(room[1].error == "Player 3 stopped answering", "the guest: %s", room[1].error.c_str());
    CHECK(room[0].waited_for == 4 && room[1].waited_for == 4, "waited for %X and %X", room[0].waited_for.load(),
          room[1].waited_for.load());
    CHECK(stopped[0].error == "You stopped waiting for Player 3", "the host: %s", stopped[0].error.c_str());
    CHECK(stopped[1].error == "Player 3 stopped answering", "the guest: %s", stopped[1].error.c_str());
    CHECK(no_host[1].error == "The host stopped answering" && no_host[1].waited_for == 1, "the guest: %s, for %X",
          no_host[1].error.c_str(), no_host[1].waited_for.load());
    CHECK(twice[0].error == "Player 3 didn't come back in time", "the host: %s", twice[0].error.c_str());
    CHECK(twice[1].error == "The host ended the match", "the guest: %s", twice[1].error.c_str());
}

void test_leaves() {
    Room guest(3), host(3), late(2);
    guest[1].quits_at = 150;
    host[0].quits_at = 150;
    late[1].closes = {150};
    late[1].away = 2500;
    late[0].stops_waiting = true;  // about 2 s in
    late[0].stays = 6;
    auto t0 = now_ms();
    std::thread a([&] { guest.run(); }), b([&] { host.run(); }), c([&] { late.run(); });
    a.join();
    b.join();
    CHECK(now_ms() - t0 < 7000, "they waited %lld ms", (long long)(now_ms() - t0));
    c.join();
    CHECK(guest[0].error == "Player 2 left the match" && guest[2].error == guest[0].error, "the host: %s; the guest: %s",
          guest[0].error.c_str(), guest[2].error.c_str());
    CHECK(!guest[0].waited_for && !guest[2].waited_for, "somebody waited");
    CHECK(host[1].error == "The host ended the match" && host[2].error == host[1].error, "the guests: %s; %s",
          host[1].error.c_str(), host[2].error.c_str());
    CHECK(late[0].error == "You stopped waiting for Player 2", "the host: %s", late[0].error.c_str());
    CHECK(late[1].error == "The host ended the match", "too late: %s", late[1].error.c_str());
}

void test_back_diff() {
    Room room(3);
    for (auto& p : room.players) p->cfg.repair = false;
    room[1].cfg.break_at = 150;
    room[1].cfg.break_offset = 0x1000;
    room.run();
    room.check("a difference after a turn save", 2, true);
}

// One process that goes round three places, another at every frame, so a copy that compares any other frame's is found
// out. The calls' numbers are each copy's own.
using Numbers = std::function<uint32_t(uint32_t frame)>;

std::function<Game::Outside(uint32_t)> sleeper(uint64_t build, uint64_t exact, Numbers calls, uint32_t register_s0 = 5) {
    return [=](uint32_t frame) {
        return Game::Outside{
            build, build ? exact + frame : 0,
            {{0x80100000, 0x80001000, 0x80200000, calls(frame), {register_s0 + frame}}}};
    };
}

void test_place() {
    const Numbers round = [](uint32_t f) { return 1 + f % 3; };
    const Numbers other_order = [](uint32_t f) { return 3 - f % 3; };
    // One of its places has two numbers, the second from a frame on, as where a compiler gave a loop's first pass its own
    // code. The repair comes some 20 to 40 frames past the difference at 150.
    const Numbers split = [=](uint32_t f) { return f >= 100 ? round(f) + 3 : round(f); };
    const Numbers late = [=](uint32_t f) { return f >= 150 ? round(f - 10) : round(f); };
    const Numbers fresh = [=](uint32_t f) { return f >= 155 ? 4 : round(f); };
    const Numbers fresh_too = [=](uint32_t f) { return f >= 155 ? 9 : round(f); };
    const Numbers fresh_second = [=](uint32_t f) { return f >= 165 ? 5 : f >= 155 ? 4 : round(f); };
    struct Case {
        const char* name;
        std::function<Game::Outside(uint32_t)> host, guest;
        uint32_t break_at;
        bool repaired, saved;
    } cases[] = {
        {"one build, the same place", sleeper(7, 1, round), sleeper(7, 1, other_order), 150, true, true},
        {"one build, another place", sleeper(7, 1, round), sleeper(7, 1001, round), 150, false, true},
        {"two builds, the same place", sleeper(7, 1, round), sleeper(8, 4, other_order), 150, true, true},
        {"two builds, two numbers in the guest", sleeper(7, 1, round), sleeper(8, 4, split), 150, true, true},
        {"two builds, two numbers in the host", sleeper(7, 1, split), sleeper(8, 4, round), 150, true, true},
        {"two builds, one behind", sleeper(7, 1, round), sleeper(8, 1, late), 150, false, true},
        {"one build, other registers", sleeper(7, 1, round), sleeper(7, 1, round, 1005), 150, true, true},
        {"two builds, other registers", sleeper(7, 1, round), sleeper(8, 1, round, 1005), 150, true, true},
        {"two builds, a new place", sleeper(7, 1, fresh), sleeper(8, 4, fresh_too), 150, true, true},
        {"two builds, a new place in one", sleeper(7, 1, round), sleeper(8, 4, fresh), 150, false, true},
        {"two builds, the next new place", sleeper(7, 1, fresh), sleeper(8, 4, fresh_second), 150, false, true},
        {"a page, the same place", sleeper(7, 1, round), sleeper(0, 0, [](uint32_t) { return 0; }), 150, true, true},
        {"a page, a new place", sleeper(7, 1, fresh), sleeper(0, 0, [](uint32_t) { return 0; }), 150, true, true},
        {"a page, other registers", sleeper(7, 1, round), sleeper(0, 0, [](uint32_t) { return 0; }, 1005), 150, false,
         true},
        {"another place, no turn saved", sleeper(7, 1, round), sleeper(7, 1001, round), 20, false, false},
    };
    std::vector<std::thread> all;
    for (const Case& c : cases) {
        all.emplace_back([&c] {
            Room room(2);
            room[0].outside = c.host;
            room[1].outside = c.guest;
            room[1].cfg.break_at = c.break_at;
            room[1].cfg.break_offset = 0x1000;
            room.run();
            if (!c.saved) {
                for (auto& p : room.players) {
                    CHECK(p->error == "The game went out of step and couldn't be repaired", "%s: player %d: %s", c.name,
                          p->seat + 1, p->error.c_str());
                    CHECK(!p->finished && p->matches == 1 && p->agreed.size() < 80, "%s: player %d played %zu frames",
                          c.name, p->seat + 1, p->agreed.size());
                }
                return;
            }
            room.check(c.name, c.repaired ? 1 : 2, !c.repaired);
            CHECK(room[1].repaired == (c.repaired ? 1u : 0u), "%s: %u repairs", c.name, room[1].repaired);
            const auto& got = room[1].registers;
            CHECK(c.repaired ? got.size() == 1 && got[0].registers[0] > 150 && got[0].registers[0] < 250 : got.empty(),
                  "%s: the host's registers didn't come", c.name);
        });
    }
    for (auto& t : all) t.join();

    // what was out of step tells nothing, nor what comes after
    PlaceLog log;
    auto one = [](uint32_t calls) { return std::vector<PlaceLog::Process>{{1, 2, 3, calls, {}}}; };
    for (uint32_t f = 0; f < 40; f++) log.add(f, one(1 + f / 10));
    CHECK(log.last(one(2), 40, {})[0].frame == 19, "last at 2: %u", log.last(one(2), 40, {})[0].frame);
    CHECK(log.last(one(2), 40, {{15, 30}})[0].frame == 14, "in a gap: %u", log.last(one(2), 40, {{15, 30}})[0].frame);
    CHECK(!log.last(one(2), 40, {{10, 14}, {14, 20}})[0].ever, "seen in a gap alone");
    CHECK(!log.last(one(3), 20, {})[0].ever && log.last(one(4), 20, {})[0].order == 1, "seen after alone");
    CHECK(log.was_at(one(2)[0], 1, 10) && !log.was_at(one(2)[0], 1, 20) && !log.was_at(one(2)[0], 1, 40), "was at 2");
    log.add(40, {});
    CHECK(!log.was_at(one(4)[0], 1, 40) && log.was_at(one(4)[0], 1, 39), "gone at 40");
}

void test_back_loop() {
    Room room(2);
    room[1].closes = {50, 50, 50, 50, 50, 50};
    room[1].cfg.wait_ms = room[0].cfg.wait_ms = 2000;
    room.run();
    CHECK(room[0].matches == 1 + int(MAX_RETURNS), "the host was in %d matches", room[0].matches);
    CHECK(room[0].error == "The game closed again and again in the same turn", "the host: %s", room[0].error.c_str());
    // with a turn saved between, it may come back each time
    Room fine(2);
    fine[1].closes = {150, 150, 150, 150, 150};
    fine.run();
    fine.check("closes each turn", 6, true);
}

int main(int argc, char** argv) {
    std::string logs = (std::filesystem::temp_directory_path() / "netplay-loopback").string();
    std::filesystem::remove_all(logs);
    std::filesystem::create_directories(logs);
    struct T {
        const char* name;
        std::function<void()> run;
    } tests[] = {
        {"pads", test_pads},
        {"delay", test_ping_delay},
        {"loss", test_loss},
        {"repair", [&] { test_repair_planted(logs + "/repair"); }},
        {"repair8mb", [&] { test_repair_past_8mb(logs + "/repair8mb"); }},
        {"restart", test_restart},
        {"refused", test_refused},
        {"replay", [&] { test_replay(logs); }},
        {"aspect", [&] { test_aspect(logs); }},
        {"noise", test_noise_list},
        {"takeover", test_takeover},
        {"links", test_links},
        {"saves", test_extra_save},
        {"back", [] { back(0); }},
        {"backloss", [] { back(0.2); }},
        {"backeve", test_back_eve},
        {"gone", test_gone},
        {"leaves", test_leaves},
        {"backdiff", test_back_diff},
        {"place", test_place},
        {"backloop", test_back_loop},
    };
    std::filesystem::create_directories(logs + "/repair");
    std::filesystem::create_directories(logs + "/repair8mb");
    for (auto& t : tests) {
        bool wanted = argc < 2;
        for (int i = 1; i < argc; i++) {
            wanted = wanted || std::string(argv[i]) == t.name;
        }
        if (!wanted) {
            continue;
        }
        int before = failures;
        auto t0 = now_ms();
        std::printf("%s\n", t.name);
        std::fflush(stdout);
        t.run();
        std::printf("%s: %s (%lld ms)\n", t.name, failures == before ? "passed" : "FAILED",
                    (long long)(now_ms() - t0));
        std::fflush(stdout);
    }
    std::printf(failures ? "%d checks failed\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
