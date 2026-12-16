// One emulated player for the netplay harness (tools/netplay/emu.py): the engine's netplay core driving a made-up
// game, paced like a game and set up the way a game is (the MPNET_* environment, docs/netplay.md), with no window,
// GPU or ROM. Its "game" is 2 MB of RDRAM changed each frame from the agreed inputs only, plus a range each copy fills
// with its own noise (on the noise list), so two copies in step have the same fingerprint every frame.
//
//   netplay_emu --frames N [--fps 60] [--linger-ms 3000]
//
// Pads: MPNET_PADS (pads.h), random:<1000 + seat> by default. It plays N frames at --fps (a frame that had to wait
// for the others is late, and the next is a frame after it, as a game's would be at its next vblank), then plays on
// for --linger-ms, so a copy that finishes first does not leave the others waiting, and leaves. MPNET_LAG,
// MPNET_RECORD and MPNET_LOG work as in a game. Prints one JSON line of results; exits 0 when it played N frames.
#include <chrono>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <timeapi.h>
#endif

#include "../netplay.h"
#include "../pads.h"

using namespace netplay;

namespace {

constexpr uint32_t RDRAM = 2 * 1024 * 1024;
constexpr uint32_t NOISE_AT = 0x8000, NOISE_END = 0x8400;

// The made-up game's frame: changes RDRAM from the agreed inputs only, plus this copy's own noise.
void play(std::vector<uint8_t>& ram, const Inputs& a, std::mt19937& own) {
    uint32_t state;
    std::memcpy(&state, ram.data() + 0x100, 4);
    for (int p = 0; p < PORTS; p++) {
        state = state * 31 + a.pads[p][0] + a.pads[p][1] * 7 + a.err[p];
    }
    state = state * 31 + a.facts;
    std::memcpy(ram.data() + 0x100, &state, 4);
    uint32_t at = 0x10000 + (state % ((RDRAM - 0x10000) / 4)) * 4;  // somewhere in all of RDRAM's buckets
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

GameSet identity() {
    GameSet s;
    GameItem prog;
    prog.kind = ItemKind::Program;
    prog.version = "emu 1";
    s.push_back(prog);
    GameItem rom;
    rom.kind = ItemKind::Rom;
    std::memcpy(rom.code.data(), "netplay emulator", 16);
    s.push_back(rom);
    return s;
}

const char* arg(int argc, char** argv, const char* name, const char* def) {
    for (int i = 1; i + 1 < argc; i++) {
        if (std::strcmp(argv[i], name) == 0) return argv[i + 1];
    }
    return def;
}

std::string json_text(const std::string& s) {
    std::string out = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        if (uint8_t(c) < 0x20) c = ' ';
        out += c;
    }
    return out + "\"";
}

}  // namespace

int main(int argc, char** argv) {
    uint32_t frames = uint32_t(std::strtoul(arg(argc, argv, "--frames", "600"), nullptr, 10));
    double fps = std::strtod(arg(argc, argv, "--fps", "60"), nullptr);
    int64_t linger_ms = std::strtoll(arg(argc, argv, "--linger-ms", "3000"), nullptr, 10);
    if (frames == 0 || fps <= 0) {
        std::fprintf(stderr, "netplay_emu --frames N [--fps 60] [--linger-ms 3000], set up by MPNET_*\n");
        return 2;
    }
#ifdef _WIN32
    timeBeginPeriod(1);  // sleeps to the millisecond, as a game's frame pacing
#endif
    std::string error;
    Config cfg = config_from_env(error);
    if (cfg.role == Role::Off) {
        std::fprintf(stderr, "netplay_emu: %s\n", error.empty() ? "set MPNET_HOST or MPNET_JOIN" : error.c_str());
        return 2;
    }

    std::vector<uint8_t> ram(RDRAM, 0);
    std::mt19937 own(uint32_t(std::chrono::steady_clock::now().time_since_epoch().count()));
    int restarts_seen = 0;
    Game g;
    g.id = "emu";
    g.rdram_size = RDRAM;
    g.noise.push_back(NoiseRange{Range{NOISE_AT, NOISE_END}, -1, "each copy's own noise"});
    g.identity = identity;
    g.save = [] { return std::vector<uint8_t>{'s', 'a', 'v', 'e'}; };
    g.use_save = [](const std::vector<uint8_t>&) {};
    g.turn_save = [] { return std::vector<uint8_t>{'t', 'u', 'r', 'n'}; };
    g.restart = [&](const std::vector<uint8_t>&) {
        restarts_seen++;
        std::fill(ram.begin(), ram.end(), 0);
    };

    Session s(g, cfg);
    bool connected = s.connect();
    uint32_t played = 0;
    std::string why = connected ? "" : s.error();
    PadSource pads;
    std::string spec = std::getenv("MPNET_PADS") ? std::getenv("MPNET_PADS") : "";
    if (spec.empty()) spec = "random:" + std::to_string(1000 + s.seat());
    if (connected && !pads.open(spec, s.seat(), error)) {
        std::fprintf(stderr, "netplay_emu: %s\n", error.c_str());
        return 2;
    }

    using clock = std::chrono::steady_clock;
    auto period = std::chrono::duration_cast<clock::duration>(std::chrono::duration<double>(1.0 / fps));
    auto due = clock::now();
    auto linger_until = clock::time_point::max();
    while (connected) {
        Inputs local, a;
        local.pads[0][0] = local.pads[0][1] = pads.pad(s.frame_number() + uint32_t(s.delay()));
        for (int p = 1; p < PORTS; p++) local.err[p] = NO_CONTROLLER;
        local.facts = (s.frame_number() % 7 == 0) ? (1u << s.seat()) : 0;  // a one-bit fact now and then
        Result r = s.frame(ram.data(), local, a);
        if (r == Result::Ended) {
            if (played < frames) why = s.error();
            break;
        }
        if (r == Result::Playing) {
            play(ram, a, own);
            if (played < frames && ++played == frames) {
                linger_until = clock::now() + std::chrono::milliseconds(linger_ms);
            }
        }
        if (clock::now() >= linger_until) break;
        // the next frame at the next "vblank": a frame late from waiting is not made up for
        due += period;
        auto now = clock::now();
        if (due < now) {
            due = now;
        } else {
            std::this_thread::sleep_until(due);
        }
    }
    if (connected) s.leave();

    const Stats& st = s.stats();
    std::printf(
        "{\"seat\": %d, \"seats\": %d, \"delay\": %d, \"wanted\": %u, \"played\": %u, \"ended\": %s, "
        "\"mismatches\": %u, \"first_difference\": %lld, \"repairs\": %u, \"repairs_ok\": %u, \"restarts\": %d, "
        "\"waits\": %u, \"wait_max_ms\": %u, \"ping_ms\": %u}\n",
        s.seat(), s.seats(), s.delay(), frames, played, json_text(why).c_str(), st.mismatches,
        st.first_difference == 0xFFFFFFFFu ? -1LL : (long long)st.first_difference, st.repairs, st.repairs_ok,
        restarts_seen, st.waits, st.wait_max_ms, st.ping_ms);
    std::fflush(stdout);
    return played == frames ? 0 : 1;
}
