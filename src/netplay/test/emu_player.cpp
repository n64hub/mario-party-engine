// One emulated player for the netplay harness (tools/netplay/emu.py): the engine's netplay core driving a made-up
// game, paced like a game and set up the way a game is (the MPNET_* environment, docs/netplay.md), with no window,
// GPU or ROM. Its "game" is 2 MB of RDRAM changed each frame from the agreed inputs only, plus a range each copy fills
// with its own noise (on the noise list), so two copies in step have the same fingerprint every frame.
//
//   netplay_emu --frames N [--fps 60] [--linger-ms 3000] [--hitch-ms 300 --hitch-every 200]
//   netplay_emu --join-room HOST:PORT --room-game GAME_ID [--name NAME] [--room-seconds 120] --frames N ...
//   netplay_emu --host-code --room-players N [--name NAME] [--room-seconds 120] --frames N ...
//   netplay_emu --join-code CODE [--name NAME] [--room-seconds 120] --frames N ...
//   netplay_emu --note CODE "TEXT" [--answer PREFIX]
//   ... --relaunch: the room's match is played by a new copy of this program (relaunch.h)
//
// --join-room joins a game's Online room (lobby.h, online play's screen) at HOST:PORT as a player does, with the
// game id's room key (room_key), says it is ready and prints each change of the room on stderr; once the host starts
// the match it plays it as below, on the room's socket and settings. Its game is this made-up one, so a game's room
// shows it as a different game, as it must, and its host can't start with it there.
//
// --host-code hosts a room by room code (room_code.h: the mailbox, MPNET_MAILBOX, and the hole punch, MPNET_STUN) and
// prints {"code": "..."} on stdout at once; once --room-players are in it, ready and on the same game, it gives seat s
// game port s and starts the match. --join-code joins by that code, says it is ready and waits for the start
// (tools/netplay/test_room_code.py runs them over a stand-in mailbox, or the real one).
//
// --note puts a note of its own making in the mailbox of the room CODE names (a game of another version, for a test), and
// with --answer waits up to 10 s for one that starts with PREFIX and prints it as {"note": "..."}.
//
// --relaunch, after a room: the match is handed to a new copy of this program (relaunch.h's hand_over, as a game whose
// room is in its own menus starts again into the match), which plays it and prints the results through this one's
// output; this copy waits for it and exits with its exit code. The new copy says "relaunched": true.
//
// Pads: MPNET_PADS (pads.h), random:<1000 + seat> by default. It plays N frames at --fps (a frame that had to wait
// for the others is late, and the next is a frame after it, as a game's would be at its next vblank), then plays on
// for --linger-ms, so a copy that finishes first does not leave the others waiting, and leaves. --hitch-ms: its PC
// stops for that long every --hitch-every frames (a disk, a shader, another program), and plays on. MPNET_LAG,
// MPNET_RECORD and MPNET_LOG work as in a game. Prints one JSON line of results; exits 0 when it played N frames.
#include <algorithm>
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

#include "../lobby.h"
#include "../mailbox.h"
#include "../netplay.h"
#include "../pads.h"
#include "../relaunch.h"
#include "../room_code.h"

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

bool has(int argc, char** argv, const char* name) {
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], name) == 0) return true;
    }
    return false;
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

std::string room_line(const LobbyView& v) {
    static const char* stages[] = {"connecting", "in the room", "started", "closed"};
    static const char* checks[] = {"checking", "same game", "different game"};
    std::string s = std::string("room: ") + stages[int(v.stage)] + (v.why.empty() ? "" : " (" + v.why + ")");
    for (auto& p : v.players) {
        s += "\n  seat " + std::to_string(p.seat) + ": " + p.name + (p.you ? " (you)" : "") + ", " + checks[int(p.check)] +
             (p.ready ? ", ready" : "") + ", ping " + std::to_string(p.ping_ms) + " ms";
    }
    for (auto& d : v.differences) s += "\n  differs: " + d;
    return s;
}

// Waits in the room for the match to start: the match's settings and socket, or false. host_players > 0: the host
// starts it once that many are in, ready and on the same game, seat s on port s.
bool wait_room(Lobby* room, Lobby::Match& match, std::string& why, int64_t seconds, int host_players = 0) {
    if (!room) return false;
    if (!host_players) room->set_ready(true);
    std::string last;
    int64_t until = now_ms() + seconds * 1000;
    while (now_ms() < until) {
        LobbyView v = room->view();
        std::string line = room_line(v);
        if (line != last) {
            std::fprintf(stderr, "%s\n", line.c_str());
            last = line;
        }
        if (host_players && v.stage == LobbyStage::InRoom && int(v.players.size()) == host_players) {
            for (int p = 0; p < PORTS; p++) {
                std::string who = p < host_players ? std::to_string(p) + ".0" : "-";
                if (v.ports[p] != who) room->set_port(p, who);
            }
            room->start();  // false until every guest is ready and the same
        }
        if (v.stage == LobbyStage::Started) {
            match = room->take_match();
            return true;
        }
        if (v.stage == LobbyStage::Closed) {
            why = v.why;
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    why = "the match didn't start in " + std::to_string(seconds) + " s";
    room->leave();
    return false;
}

// Joins the room at `where` (the game id's room key) and waits for the host to start it.
bool join_room(const std::string& where, Lobby::Match& match, std::string& why, const std::string& game_id,
               const std::string& name, int64_t seconds) {
    size_t colon = where.rfind(':');
    Addr host;
    if (colon == std::string::npos ||
        !resolve(where.substr(0, colon).c_str(), uint16_t(std::atoi(where.c_str() + colon + 1)), host)) {
        why = "--join-room " + where + " isn't HOST:PORT";
        return false;
    }
    LobbyOptions o;
    o.name = name;
    o.set = identity();
    o.key = room_key(game_id);
    std::unique_ptr<Lobby> room = Lobby::join(host, o, why);
    return wait_room(room.get(), match, why, seconds);
}

// Hosts (code empty) or joins a room by room code and waits for its match.
bool code_room(const char* code, int players, Lobby::Match& match, std::string& why, const std::string& name,
               int64_t seconds) {
    LobbyOptions o;
    o.name = name;
    o.set = identity();
    RoomCodeOptions opt = room_code_options();
    opt.host_line_ms = int(std::min<int64_t>(opt.host_line_ms, seconds * 1000));
    std::unique_ptr<Lobby> room;
    if (code) {
        room = join_by_code(code, o, why, opt);
    } else {
        std::string made;
        room = host_by_code(o, made, why, opt);
        if (room) {
            std::printf("{\"code\": %s}\n", json_text(made).c_str());
            std::fflush(stdout);
        }
    }
    return wait_room(room.get(), match, why, seconds, code ? 0 : players);
}

// --note: exit 0 when the note was posted and the answer, if one is wanted, came.
int one_note(const char* code, const char* text, const char* answer) {
    RoomSecret secret;
    std::string why;
    if (read_room_code(code, secret) != CodeRead::Ok) return 2;
    Mailbox mailbox(secret.data(), secret.size(), mailbox_server());
    if (!mailbox.post(text, why)) {
        std::fprintf(stderr, "netplay_emu: %s\n", why.c_str());
        return 1;
    }
    if (!answer) return 0;
    std::string note;
    for (int64_t until = now_ms() + 10000; now_ms() < until;) {
        if (!mailbox.take(note, 250) || note.rfind(answer, 0) != 0) continue;
        std::printf("{\"note\": %s}\n", json_text(note).c_str());
        return 0;
    }
    return 1;
}

}  // namespace

int main(int argc, char** argv) {
    uint32_t frames = uint32_t(std::strtoul(arg(argc, argv, "--frames", "600"), nullptr, 10));
    double fps = std::strtod(arg(argc, argv, "--fps", "60"), nullptr);
    int64_t linger_ms = std::strtoll(arg(argc, argv, "--linger-ms", "3000"), nullptr, 10);
    int64_t hitch_ms = std::strtoll(arg(argc, argv, "--hitch-ms", "0"), nullptr, 10);
    uint32_t hitch_every = std::max(1u, uint32_t(std::strtoul(arg(argc, argv, "--hitch-every", "200"), nullptr, 10)));
    if (frames == 0 || fps <= 0) {
        std::fprintf(stderr, "netplay_emu --frames N [--fps 60] [--linger-ms 3000], set up by MPNET_*\n");
        return 2;
    }
    for (int i = 1; i + 2 < argc; i++) {
        if (std::strcmp(argv[i], "--note") == 0) {
            return one_note(argv[i + 1], argv[i + 2], arg(argc, argv, "--answer", nullptr));
        }
    }
#ifdef _WIN32
    // Sleeps to the millisecond, as a game's frame pacing. Windows 11 ignores a process's timer resolution while it
    // has no visible window (this one never has), so a sleep took a whole 15.6 ms tick and every copy hitched, unless
    // the process says the resolution matters to it.
    PROCESS_POWER_THROTTLING_STATE throttling = {};
    throttling.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    throttling.ControlMask = PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;
    throttling.StateMask = 0;
    SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &throttling, sizeof throttling);
    timeBeginPeriod(1);
#endif
    std::string error;
    Config cfg;
    Lobby::Match match;
    bool from_room = false, relaunched = false;
    if (take_handed_match(match, error)) {
        cfg = match.config;
        from_room = relaunched = true;
    } else if (!error.empty()) {
        std::fprintf(stderr, "netplay_emu: %s\n", error.c_str());
        std::printf("{\"room\": %s}\n", json_text(error).c_str());
        return 1;
    } else if (const char* where = arg(argc, argv, "--join-room", nullptr)) {
        const char* game_id = arg(argc, argv, "--room-game", nullptr);
        if (!game_id) {
            std::fprintf(stderr, "netplay_emu: --join-room needs --room-game GAME_ID\n");
            return 2;
        }
        if (!join_room(where, match, error, game_id, arg(argc, argv, "--name", "Emulated player"),
                       std::strtoll(arg(argc, argv, "--room-seconds", "120"), nullptr, 10))) {
            std::fprintf(stderr, "netplay_emu: %s\n", error.c_str());
            std::printf("{\"room\": %s}\n", json_text(error).c_str());
            return 1;
        }
        cfg = match.config;
        from_room = true;
    } else if (arg(argc, argv, "--join-code", nullptr) || (argc > 1 && has(argc, argv, "--host-code"))) {
        const char* code = arg(argc, argv, "--join-code", nullptr);
        int players = std::atoi(arg(argc, argv, "--room-players", "2"));
        if (!code_room(code, players, match, error, arg(argc, argv, "--name", "Emulated player"),
                       std::strtoll(arg(argc, argv, "--room-seconds", "120"), nullptr, 10))) {
            std::fprintf(stderr, "netplay_emu: %s\n", error.c_str());
            std::printf("{\"room\": %s}\n", json_text(error).c_str());
            return 1;
        }
        cfg = match.config;
        from_room = true;
    } else {
        cfg = config_from_env(error);
    }
    if (from_room && !relaunched && has(argc, argv, "--relaunch")) {
        std::fflush(stdout);
        std::fflush(stderr);
        int64_t child = 0;
        std::vector<std::string> args = {"--frames", arg(argc, argv, "--frames", "600"), "--fps",
                                         arg(argc, argv, "--fps", "60"), "--linger-ms",
                                         arg(argc, argv, "--linger-ms", "3000")};
        if (!hand_over(std::move(match), args, error, &child)) {
            std::fprintf(stderr, "netplay_emu: %s\n", error.c_str());
            std::printf("{\"room\": %s}\n", json_text(error).c_str());
            return 1;
        }
        return wait_child(child);
    }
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
    g.frame_rate = fps;
    g.noise.push_back(NoiseRange{Range{NOISE_AT, NOISE_END}, -1, "each copy's own noise"});
    g.identity = identity;
    g.save = [] { return std::vector<uint8_t>{'s', 'a', 'v', 'e'}; };
    g.use_save = [](const std::vector<uint8_t>&) {};
    g.turn_save = [] { return std::vector<uint8_t>{'t', 'u', 'r', 'n'}; };
    g.restart = [&](const std::vector<uint8_t>&) {
        restarts_seen++;
        std::fill(ram.begin(), ram.end(), 0);
    };

    // (a sealed socket takes nothing in the clear, so a match that plays on one is sealed on both sides)
    const bool sealed = cfg.seal != no_seal && match.socket.seal_key() == cfg.seal;
    Session s(g, cfg);
    if (from_room) s.use_socket(std::move(match.socket), std::move(match.drop));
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
            if (hitch_ms > 0 && played < frames && played % hitch_every == 0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(hitch_ms));
            }
        }
        if (clock::now() >= linger_until) break;
        // the next frame at the next "vblank" (a frame late from waiting is not made up for), later by the pace
        due += period + std::chrono::microseconds(s.pace_us());  // the pace: a copy ahead slows a little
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
        "\"waits\": %u, \"wait_max_ms\": %u, \"ping_ms\": %u, \"linked\": %u, \"relaunched\": %s, "
        "\"sealed\": %s}\n",
        s.seat(), s.seats(), s.delay(), frames, played, json_text(why).c_str(), st.mismatches,
        st.first_difference == 0xFFFFFFFFu ? -1LL : (long long)st.first_difference, st.repairs, st.repairs_ok,
        restarts_seen, st.waits, st.wait_max_ms, st.ping_ms, st.linked, relaunched ? "true" : "false",
        sealed ? "true" : "false");
    std::fflush(stdout);
    return played == frames ? 0 : 1;
}
