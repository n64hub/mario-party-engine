// Netplay's core: delay-based lockstep between copies of a recompiled game, and a check that their game memory stays
// the same frame for frame. It knows no one game: a game fills in a netplay::Game (below) and calls Session::frame
// once a game frame, from its own once-a-frame pad flush (one engine native, src/netplay/engine_native.cpp).
//
// Only the pads and a few one-bit real-time "facts" cross the network (a bit each, the game's: is a sound still
// playing, has the song stopped, ...). Every copy plays every frame on the same inputs and facts, the agreed ones:
//
// - A star through the host (seat 0). Each copy reports its controllers and facts for frame t + D at frame t (D, its
//   input delay) and sends the report the moment it is made; the host passes each guest's on to the others as it
//   comes. Every copy makes frame f itself once every seat's report for f is in (pads by the port map, facts OR'd).
//   Frames before the first reports are the same everywhere: every fact set, no pads. Each packet repeats every
//   report the other side hasn't acknowledged, and a copy that waits resends every 10 ms.
// - The delay is each seat's own, the least that doesn't stall: from the pings at connect, then from how early its
//   reports come at the other copies (the host raises it at once on a wait, lowers it after a few seconds of a
//   frame to spare); a player's input delay setting is the least it gets. A copy that runs ahead of the others is
//   told to slow down by a fraction of a frame a frame (Session::pace_us).
// - The desync checker: each frame every copy hashes RDRAM in 256 buckets of 32 KB, minus the game's noise list,
//   and the guests send the sum to the host, which compares it with its own. At the first difference every copy
//   saves its RDRAM (tools/netplay/rdiff.py takes them apart).
// - Repair: the host picks a frame R just ahead; at R the guest that differs stops, asks the host which 32 KB areas
//   differ (its own fingerprint of each), then which 256-byte pieces in them, takes only those, writes them (never
//   into its noise ranges), checks the areas match and plays on. The host checks the next 60 frames; up to 3 tries.
//   Then the match restarts from the last turn save (the game's), everywhere.
// - At connect: the game sets (game_set.h) are compared, and a copy that differs is refused with a line for each
//   thing that differs; the host's play options apply for the match; every copy plays on the host's save.
// - Recording (a test tool): every agreed frame and the fingerprint's sum, to a file that Replay plays back on one
//   copy, checking each frame's sum.
//
// From drwienerful's mario-party-netplay-handover (native/mp3_netplay/netplay.c, docs/netplay-design.md and
// docs/netplay-lobby-v2.md), Copyright (C) 2026 drwienerful, GPL-3.0-or-later. docs/netplay.md says how to use it.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "digest.h"
#include "game_set.h"
#include "udp.h"

namespace netplay {

constexpr int PORTS = 4;
constexpr int READS = 2;       // the reads of each port a game frame takes, at most
constexpr int MAX_SEATS = 4;
constexpr uint32_t NO_CONTROLLER = 8;  // libultra's CONT_NO_RESPONSE_ERROR: no controller in that port
constexpr uint32_t RDRAM_8MB = 8 * 1024 * 1024;

// One frame's inputs: a copy's own (its controllers, by local controller) or the agreed ones (every copy's, by game
// port). A pad reading is button << 16 | (uint8_t)stick_x << 8 | (uint8_t)stick_y.
// age: how many frames before the frame they are for the facts were taken. A copy's report at frame t is for t + its
// delay, so its facts are that old, and each seat's delay is its own and moves; the agreed frame's age is its oldest
// report's (the most), the same on every copy. A game that asks "did this start after the facts were taken?" counts
// back by it (mp_netplay::facts_age), not by its own delay: copies with different delays answered that differently,
// and parted.
struct Inputs {
    uint32_t facts = 0;
    uint32_t pads[PORTS][READS] = {};
    uint32_t err[PORTS] = {};
    uint32_t age = 0;
    bool operator==(const Inputs& o) const;
};
constexpr int INPUT_WORDS = 1 + PORTS * READS + PORTS + 1;

// A match held up by a player who is gone, for the box over the game (Game::waiting).
struct Waiting {
    uint32_t who = 0;     // the players it waits for, a bit by seat
    uint32_t seconds = 0; // left before the match ends without them
    bool host = false;    // this copy is the host's: its player can stop the wait
};

// What a game gives the core. Everything is optional but the RDRAM size.
struct Game {
    // Names the game's files: saves/<id>/online.bin, the logs.
    std::string id = "game";
    uint32_t rdram_size = RDRAM_8MB;
    // How often it calls Session::frame, a second: the first input delays are worked out with it (then the frames
    // are timed).
    double frame_rate = 60.0;
    // The noise list: RDRAM two copies in step may hold differently, every range with its reason (digest.h).
    std::vector<NoiseRange> noise;
    // This frame's own noise (lists the game keeps in memory, say) and its noise mask (the bits a noise line's
    // when=N looks at), on the frame's thread, before the fingerprint.
    std::function<void(const uint8_t* rdram, std::vector<Range>& dynamic, uint32_t& noise_mask)> dynamic_noise;
    // What two copies must share (game_set.h). Without it, nothing is compared.
    std::function<GameSet()> identity;
    // The host's play options (key, value), for the match, before its first frame: on every copy, the host too.
    std::function<void(const std::vector<std::pair<std::string, std::string>>&)> apply_options;
    // The host: the save every copy plays on. Every copy (the host too): play on this save (online.bin), before the
    // game reads it.
    std::function<std::vector<uint8_t>()> save;
    std::function<void(const std::vector<uint8_t>&)> use_save;
    // The host: the save of the last turn's start (empty: none yet). Every copy: start again from it, on the same
    // frame everywhere (frame then returns Restarted, and the next frame is the new match's 0).
    std::function<std::vector<uint8_t>()> turn_save;
    std::function<void(const std::vector<uint8_t>&)> restart;
    // What of the game's state is outside RDRAM, which a repair can't bring over: where its processes are in their code
    // (process_place.h). Where two copies' processes are at other places, the match starts again rather than being
    // repaired. On the frame's thread, as every frame starts. Without it, every repair is tried.
    struct Outside {
        struct Process {
            uint32_t key = 0;
            uint32_t entry = 0;
            uint32_t sp = 0;
            uint32_t calls = 0;      // a number for the calls it sleeps in, this copy's own (places.h)
            std::array<uint32_t, 21> registers{};  // the rest it keeps over a call, which a repair brings over
        };
        uint64_t build = 0;  // the native code; 0: not known, and then the calls aren't either
        uint64_t exact = 0;  // the calls by their native addresses, in a sum: for copies of one build
        std::vector<Process> processes;
    };
    std::function<Outside()> outside;
    // The registers a repair brought, for the same processes. On the frame's thread, right after `outside`.
    std::function<void(const std::vector<Outside::Process>&)> use_registers;
    // While a frame waits for the others (true, again every 16 ms or so) and once it stops (false): the game keeps
    // its window showing the last picture and answering.
    std::function<void(bool waiting)> hold_screen;
    // After hold_screen(true), once the wait is long enough that somebody may be gone. True: this copy's player wants
    // to wait no more (heard on the host's alone).
    std::function<bool(const Waiting& waiting)> waiting;
    // Whether this program is closing because its player wants it to: the others hear that they left, rather than wait
    // for them. Any thread.
    std::function<bool()> quitting;
    // Tells the player why the match ended or was refused.
    std::function<void(const std::string& title, const std::string& text)> show_message;
    // This copy's picture's width over its height (0 or none: the game has no window shape). The match plays by the
    // widest in the room (Session::play_aspect), so that the game's memory is the same whatever each window's shape.
    std::function<float()> window_aspect;
};

enum class Role { Off, Host, Join, Replay };

struct Config {
    Role role = Role::Off;
    uint16_t port = 0;       // host: the port to listen on; guest: its own (0: any)
    Addr host;               // guest: the host's address
    int want_seat = 0;       // guest: the seat it asks for (0: the next free one)
    int seats = 2;           // host: copies in the match, the host's included
    int delay = 0;           // this player's least input delay in frames (0, Auto: the least that doesn't stall)
    uint64_t key = 0;        // packets with another key are dropped
    SealKey seal = no_seal;  // a room code's: its packets are sealed under this (udp.h); none: they go in the clear
    std::string port_map;    // host: "seat.controller" per game port, "-" for none ("0.0,1.0,-,-")
    // host: the address each seat's HELLO must come from (a room's: its guests', each checked by a cookie); a seat with
    // none set is the first free one asked for, whoever asks with the key
    Addr seat_addr[MAX_SEATS];
    std::string log_dir;     // logs and RDRAM dumps ("": no files)
    std::string record;      // record every agreed frame and sum here
    std::string replay;      // Role::Replay: play this recording back
    std::string lag_log;     // a test tool: when each frame was asked for and played, a line a frame (docs/netplay.md)
    uint32_t dump_at = 0xFFFFFFFFu;   // also save RDRAM at this frame
    bool log_places = false;          // log what is outside the memory at every frame
    uint32_t break_at = 0xFFFFFFFFu;  // test: change a word of RDRAM at this frame (a planted difference)
    uint32_t break_offset = 0x00100000u;
    int snaps = 0;           // frames of RDRAM kept, so a difference found late saves that very frame (8 MB each)
    bool repair = true;
    // a guest: reach the other guest in seat s at peer_via[s], where the room heard it (none: where the host says it
    // is). A test tool sets it too.
    Addr peer_via[MAX_SEATS];
    uint32_t give_up_ms = 60000;  // connecting: without an answer for this long, it fails (the host's room: 3x)
    // Without a player's reports for this long, the match ends (3x give_up_ms before the first frames, if longer):
    // the time a player whose game closed has to come back.
    uint32_t wait_ms = 90000;
    // The room starts its match again, everybody in the seat they had (docs/netplay.md, A player's return): only a copy
    // that knows a seat's secret gets it. The host's: every seat's secret and last address (seat_addr), the generation
    // (above any the match had), how often it started again since the last turn save, and whether its save holds
    // the match's party. A guest's: its own seat (want_seat) and that seat's secret.
    bool again = false;
    uint64_t seat_secret[MAX_SEATS] = {};
    uint32_t gen = 0;
    uint32_t returns = 0;
    bool go_on = false;
};

// The settings from the environment (MPNET_*: docs/netplay.md lists them). role Off when neither MPNET_HOST,
// MPNET_JOIN nor MPNET_REPLAY is set. error says what is wrong with one that is set wrong (role Off then).
Config config_from_env(std::string& error);
// The test settings of config_from_env (log_dir, record, dump_at, break_at, snaps, repair, give_up_ms) onto a match
// made otherwise (a room's, a handed-over one: relaunch.h).
void test_settings_from_env(Config& c);

// Whether a game shows online play (menu.h): yes, unless MPNET_ONLINE=0 hides it. A web page shows it only
// with MPNET_ONLINE=1, until online play is tested between browsers (docs/netplay.md, Online play's screen). The
// MPNET_HOST/JOIN test knobs don't ask it.
bool online_menu_on();

// A save that carries a program's own files after the game's (mp_netplay::set_extra_save): the game's bytes, the
// extra ones, their size (u32, little-endian) and 'MPXS'. split_save takes them apart again; a save without the mark
// is the game's alone, with no extra bytes.
std::vector<uint8_t> join_save(const std::vector<uint8_t>& game, const std::vector<uint8_t>& extra);
void split_save(const std::vector<uint8_t>& joined, std::vector<uint8_t>& game, std::vector<uint8_t>& extra);

// The same with a match's party after all of it (mp_netplay_turn_saved, engine_native.h), marked 'MPXP'.
std::vector<uint8_t> join_party(const std::vector<uint8_t>& save, const std::vector<uint8_t>& party);
void split_party(const std::vector<uint8_t>& joined, std::vector<uint8_t>& save, std::vector<uint8_t>& party);
// Writes bytes over the party's own from at on (mp_netplay_turn_add). False, and nothing written: the save has no party,
// they don't fit in it, or it has them already.
bool add_to_party(std::vector<uint8_t>& joined, size_t at, const std::vector<uint8_t>& bytes);

// Again: a player is back, and the match starts again (Session::again gives the Config that takes this copy into it).
enum class Result { Playing, Restarted, Ended, Again };

// Starts of one match again with no turn saved in between: a game that closes in the same turn each time isn't gone
// back to for ever.
constexpr uint32_t MAX_RETURNS = 3;

struct Stats {
    uint32_t mismatches = 0;          // host: frames a guest's fingerprint differed (repaired or not)
    uint32_t first_difference = 0xFFFFFFFFu;
    uint32_t repairs = 0, repairs_ok = 0, repair_bytes = 0;
    uint32_t restarts = 0;
    uint32_t waits = 0, wait_max_ms = 0;
    uint32_t ping_ms = 0;             // the worst ping the delay was picked from
    uint32_t linked = 0;              // guest: the other guests (a bit by seat) whose straight link opened
};

class Session {
public:
    Session(Game game, Config config);
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    // Before connect: plays over this socket rather than opening one on config.port (a punched one: punch.h). Every datagram goes to drop first, and is dropped when it says so (punch_answer_late).
    void use_socket(UdpSocket socket, std::function<bool(UdpSocket&, const uint8_t*, size_t)> drop = {});
    // Connects: the host waits for every seat, a guest for the host; the game sets are compared, the delay picked,
    // the host's options and save taken up. Blocks (calling hold_screen). False with error() when refused or no one
    // answered.
    bool connect();
    // One game frame, at its start: rdram is fingerprinted, local (this copy's controllers and facts) reported, and
    // the agreed inputs come back in agreed. Ended: the match is over (error() says why); agreed is local then.
    Result frame(uint8_t* rdram, const Inputs& local, Inputs& agreed);
    // Says goodbye to the others (the match ends for them).
    void leave();
    // This copy's way back into the match, should its game close now or the match start again (Config::again): for
    // the next Session, in this program or the next. The seats' secrets are in it. Its save is the caller's to give.
    Config again() const;
    // After Again, and after again(): the socket, for the next Session to go on with (use_socket): the others know this
    // copy by it.
    UdpSocket take_socket();
    // Whether the save the match started on holds its party, for the game to go on with (Config::go_on, the host's).
    bool go_on() const;
    // The host's game handed over the party at the start of a turn: again() goes on from there. party false: it has
    // none any more (it is back in the menus), and again() starts the match from its beginning.
    void turn_saved(bool party = true);

    int seat() const;
    int seats() const;
    // This copy's input delay now: the report frame() took at frame t is for t + delay(), read right after it. It
    // moves during a match (docs/netplay.md, Lag).
    int delay() const;
    // The pace: microseconds this copy should add to the frame it just played, because it runs ahead of the others
    // (a tenth of a frame at most; 0 mostly). A game paced by its own clock adds it to its next frame's wait.
    int pace_us() const;
    // The window shape the match plays by: the widest of every copy's Game::window_aspect at connect, the same bits on
    // every copy, for the whole match (a recording's, in a replay). 0: none (no copy gave one).
    float play_aspect() const;
    uint32_t frame_number() const;
    const std::string& error() const;
    const Stats& stats() const;
    // The lines of the last refusal (what differed).
    const std::vector<std::string>& refusal() const;
    // The seat whose player has game port `port` (-1: none).
    int port_seat(int port) const;
    // The port the session's socket is bound to (a host's, for a test that asked for any).
    uint16_t local_port() const;
    Addr local_addr6() const;  // and its IPv6 half's (none without one)

    struct State;

private:
    std::unique_ptr<State> s_;
};

}  // namespace netplay
