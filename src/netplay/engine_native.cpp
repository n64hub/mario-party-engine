// The engine's netplay native, mp_netplay_flush (engine_native.h says how a game calls it), and the engine's part of
// netplay::Game: the game check's program, ROM and mods, and the save every copy plays on (saves/<game>/online.bin,
// the host's save, or a new one). The match comes from online play's room (play_match, menu.h), from the copy of
// the program that started this one (restart_into_match, relaunch.h), from the match itself when it starts again for a
// player who is back (Result::Again), or else from the environment (MPNET_*,
// docs/netplay.md: the test harness's way); without any the native returns 0 and does nothing.
//
// A match begins at the game's boot, the one state every copy can reach. A match from a room in the running game
// (restart_into_match) takes the game back there first (recomp::restart_game), on the player's own save again if a
// match before it left the game on online.bin; where the runtime can't, a new copy of the program is that boot.
//
// From drwienerful's mario-party-netplay-handover (native/mp3_netplay/netplay.c and gameset.c), Copyright (C) 2026
// drwienerful, GPL-3.0-or-later.
#include "engine_native.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <optional>
#include <span>

#include "recomp.h"
#include "librecomp/config.hpp"
#include "librecomp/game.hpp"
#include "librecomp/helpers.hpp"
#include "librecomp/mods.hpp"
#include "ultramodern/ultramodern.hpp"
#include "ultramodern/ultra64.h"
#include "recompui/config.h"

#include "../match_settings.h"
#include "../process_place.h"
#include "../process_threads.h"
#include "../rewind.h"
#include "menu.h"
#include "pads.h"
#include "relaunch.h"
#include "return_match.h"
#include "room_overlay.h"
#ifdef MP_ROLLBACK_PROOF
#include "rollback_proof.h"
#endif
#include "sha256.h"
#include "webrtc.h"

extern std::atomic_bool exited;  // the runtime's: the program is quitting

namespace mp_display_list {
float picture_aspect();  // src/display_list.h: the window's picture's shape (src/aspect_ratio.cpp)
float play_aspect();     // the match's, or picture_aspect out of one
void set_play_aspect_source(float (*source)());
}

extern const char mp_game_code[];  // game_code.cpp, which the build writes (game_code.cmake)

namespace mp_netplay {

namespace {

enum class Phase { Unset, Off, On };
Phase phase = Phase::Unset;
std::unique_ptr<netplay::Session> current;
bool is_registered = false;
std::mutex pending_mutex;
std::unique_ptr<netplay::Lobby::Match> pending;  // from the menu's room, for the first flush
std::shared_ptr<netplay::PortForward> forward;   // the room's router forward (UPnP), removed when the match ends
bool new_save = false;                           // the room's: the match plays on a new save
bool hosting = false;                            // this copy hosts the match
bool came_back = false;                          // the match has started again before (Config::again)
bool goes_on = false;                            // mp_netplay_go_on, the same on every copy
std::vector<uint8_t> match_save;                 // the host's: what the match would start again on
std::vector<uint8_t> party;                      // the match's party in the save it started on (netplay::split_party)
std::atomic<bool> start_over_asked = false;      // restart_into_match, until the next flush
std::atomic<bool> restarts_kept = false;         // the runtime keeps the boot (allow_restarts)
std::atomic<bool> match_on = false;              // a match is on, for other threads
uint32_t flushes = 0;                            // since the boot
uint32_t repairs_seen = 0;
uint32_t agreed_age = 0;  // facts_age
netplay::PadSource pads;  // MPNET_PADS: the harness's emulated player, in place of controller 1
int64_t fast_us = 0;      // MPNET_FAST_US: test, this copy's clock runs this much fast a frame
bool paced = true;        // MPNET_NO_PACE=1: test, the pace is not taken (the numbers before it was)
std::function<std::vector<uint8_t>()> extra_take;  // set_extra_save
std::function<void(const std::vector<uint8_t>&)> extra_use;
std::function<std::vector<uint8_t>()> extra_take_match;

// The pace (Session::pace_us) moves the runtime's VI clock, which paces the game's frames: a copy ahead of the others
// has its next frames come that much later. A sleep here would not: the VIs stay on their times, and the game just
// waits less for the next. A runtime without delay_vis (an N64Recomp-browser before it) keeps its clock.
void move_clock(int64_t us) {
#ifdef ULTRAMODERN_DELAY_VIS
    if (us != 0) {
        ultramodern::delay_vis(std::chrono::microseconds(us));
    }
#else
    (void)us;
#endif
}

// This program into the hash: the code of all it is built from (game_code.cmake), which its Windows and Linux builds
// share. A page adds the build id its linker stamped it with (webrtc.h), as it plays only pages (docs/netplay.md).
void add_own_program(netplay::Sha256& hash) {
    hash.add(mp_game_code, std::strlen(mp_game_code));
#if defined(__EMSCRIPTEN__)
    std::vector<uint8_t> id = netplay::page_build_id();
    hash.add("page", 4);
    hash.add(id.data(), id.size());
#endif
}

std::array<uint8_t, 16> first16(const std::array<uint8_t, 32>& h) {
    std::array<uint8_t, 16> out{};
    std::copy_n(h.begin(), 16, out.begin());
    return out;
}

std::string u8_to_string(const std::u8string& s) { return std::string(s.begin(), s.end()); }

std::vector<uint8_t> read_file(const std::filesystem::path& path) {
    std::ifstream f(path, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

// The setting as the player's own options menu names it, for the line that says it differs: "Board Movement" and "Fast",
// not "board_movement" and "1".
void name_as_in_menu(netplay::GameItem& setting) {
    for (const recomp::config::Config* config :
         {&recompui::config::get_general_config(), &recompui::config::get_graphics_config()}) {
        if (!config->has_option(setting.id)) {
            continue;
        }
        const recomp::config::ConfigOption& option = config->get_option(setting.id);
        setting.name = option.name;
        const auto* choices = std::get_if<recomp::config::ConfigOptionEnum>(&option.variant);
        const auto value = config->get_option_value(setting.id);
        if (const uint32_t* chosen = choices ? std::get_if<uint32_t>(&value) : nullptr) {
            auto it = choices->find_option_from_value(*chosen);
            if (it != choices->options.end()) {
                setting.version = it->name;
            }
        }
        return;
    }
}

// The option on the player's General or Graphics tab, null when neither has it.
const recomp::config::Config* config_with(const std::string& key) {
    for (const recomp::config::Config* config :
         {&recompui::config::get_general_config(), &recompui::config::get_graphics_config()}) {
        if (config->has_option(key)) return config;
    }
    return nullptr;
}

// The host's settings for the match (setting_option), which mp_match_setting gives the game in place of the player's.
std::mutex host_settings_mutex;
std::vector<std::pair<std::string, uint32_t>> host_settings;
std::atomic<bool> host_settings_on{false};
std::atomic<uint32_t> host_settings_taken{0}; // how many matches took them: mp_match_number

void drop_host_settings() {
    std::lock_guard<std::mutex> lock(host_settings_mutex);
    host_settings_on = false;
    host_settings.clear();
}

// Of the host's options, the choices on the player's tabs, each only with a value it can have.
void take_host_settings(const std::vector<std::pair<std::string, std::string>>& given) {
    std::lock_guard<std::mutex> lock(host_settings_mutex);
    host_settings.clear();
    for (const auto& [key, text] : given) {
        const recomp::config::Config* config = config_with(key);
        if (!config) continue;
        const auto* choices = std::get_if<recomp::config::ConfigOptionEnum>(&config->get_option(key).variant);
        uint32_t value = 0;
        auto [end, bad] = std::from_chars(text.data(), text.data() + text.size(), value);
        if (!choices || bad != std::errc() || end != text.data() + text.size() ||
            choices->find_option_from_value(value) == choices->options.end()) {
            continue;
        }
        host_settings.emplace_back(key, value);
        const auto own = config->get_option_value(key);
        if (const uint32_t* mine = std::get_if<uint32_t>(&own); mine && *mine != value) {
            std::fprintf(stderr, "[netplay] %s: the host's for the match (%u, own %u)\n", key.c_str(), value, *mine);
        }
    }
    host_settings_on = !host_settings.empty();
    host_settings_taken++;
}

std::array<uint8_t, 16> rom_code() {
    std::span<const uint8_t> bytes = recomp::get_rom();
    return first16(netplay::sha256(bytes.data(), bytes.size()));
}
std::optional<std::array<uint8_t, 16>> kept_rom_code; // keep_rom_code

// What two copies must share: this program, the ROM, the mods that are on (in their order) and the game's settings,
// and the host's play options.
netplay::GameSet identity_of(const std::string& mod_game_id, bool with_rom) {
    netplay::GameSet set;
    netplay::GameItem program;
    program.kind = netplay::ItemKind::Program;
    program.version = recomp::get_project_version().to_string();
    netplay::Sha256 built_from;
    add_own_program(built_from);
    program.code = first16(built_from.finish());
    set.push_back(program);

    if (with_rom) {
        netplay::GameItem rom;
        rom.kind = netplay::ItemKind::Rom;
        rom.code = kept_rom_code ? *kept_rom_code : rom_code();
        set.push_back(rom);
    }

    std::vector<recomp::mods::ModDetails> mods = recomp::mods::get_all_mod_details(mod_game_id);
    std::vector<std::pair<size_t, const recomp::mods::ModDetails*>> on;
    for (const auto& m : mods) {
        if (recomp::mods::is_mod_enabled(m.mod_id)) {
            on.emplace_back(recomp::mods::get_mod_order_index(m.mod_id), &m);
        }
    }
    std::sort(on.begin(), on.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& [order, m] : on) {
        netplay::GameItem mod;
        mod.kind = netplay::ItemKind::Mod;
        mod.id = m->mod_id;
        mod.version = m->version.to_string();
        mod.name = m->display_name;
        netplay::Sha256 file;
        std::filesystem::path path = recomp::mods::get_mod_filename(m->mod_id);
        if (std::filesystem::is_regular_file(path) && file.add_file(path)) {
            mod.code = first16(file.finish());
        }
        set.push_back(mod);
    }

    Hooks& h = hooks();
    if (h.settings) {
        for (auto& [key, value] : h.settings()) {
            netplay::GameItem s;
            s.kind = netplay::ItemKind::Setting;
            s.id = key;
            s.version = value;
            name_as_in_menu(s);
            set.push_back(s);
        }
    }
    if (h.options) {
        for (auto& o : h.options()) {
            netplay::GameItem opt;
            opt.kind = netplay::ItemKind::Option;
            opt.id = o.key;
            opt.version = o.value;
            opt.name = o.name;
            set.push_back(opt);
        }
    }
    return set;
}

netplay::GameSet identity() { return identity_of(recomp::current_mod_game_id(), true); }

// The save's size for the game's save type (librecomp's pi.cpp get_save_size, which it doesn't export).
size_t save_size() {
    switch (recomp::get_save_type()) {
        case recomp::SaveType::AllowAll:
        case recomp::SaveType::Flashram: return 0x20000;
        case recomp::SaveType::Sram: return 0x8000;
        case recomp::SaveType::Eep16k: return 0x800;
        case recomp::SaveType::Eep4k: return 0x200;
        default: return 0;
    }
}

// Every copy, the host too, plays the match on saves/<game>/online.bin, which starts as the host's save: the
// players' own saves are untouched by it.
// A new save is all zeroes, as librecomp starts one. A save shorter than the game's (none yet) is filled out with zeroes
// too: librecomp reads a save file over what it holds, so a short one would leave each copy's own save behind it.
// With set_extra_save, the program's own bytes go after the game's (netplay::join_save; none on a new save), and the
// game's part is exactly the game's save's size, so that they can be taken apart again.
// in_match: the program's bytes as the match has them.
std::vector<uint8_t> save_now(bool fresh, bool in_match = false) {
    std::vector<uint8_t> bytes = fresh ? std::vector<uint8_t>() : read_file(ultramodern::get_save_file_path());
    if (bytes.size() < save_size()) bytes.resize(save_size(), 0);
    if (extra_take) {
        if (save_size()) bytes.resize(save_size());
        const auto& take = in_match && extra_take_match ? extra_take_match : extra_take;
        return netplay::join_save(bytes, fresh ? std::vector<uint8_t>() : take());
    }
    return bytes;
}

// The largest party a game may hand over (mp_netplay_turn_saved): far over any of theirs.
constexpr uint32_t PARTY_MOST = 0x10000;

// What the host's match starts on: its own save, or what the match had when it started again.
std::vector<uint8_t> own_save() {
    if (match_save.empty()) match_save = save_now(new_save);
    return match_save;
}

// The bytes are the host's: whatever their size, online.bin gets exactly the game's save's (cut or filled out), at its
// one fixed path, and is only ever read as the save.
// The match's party, when it goes on with one, is kept for mp_netplay_go_on. With set_extra_save, the program's part is
// handed to its use first (empty: none came, or a new save).
void play_on_save(const std::vector<uint8_t>& given) {
    std::vector<uint8_t> bytes;
    netplay::split_party(given, bytes, party);
    if (extra_use) {
        std::vector<uint8_t> joined = std::move(bytes), extra;
        netplay::split_save(joined, bytes, extra);
        extra_use(extra);
    }
    if (save_size()) bytes.resize(save_size(), 0);
    std::u8string id = recomp::current_game_id();
    std::filesystem::path dir = recomp::get_config_path() / "saves" / id;
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    {
        std::ofstream f(dir / "online.bin", std::ios::binary | std::ios::trunc);
        f.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    }
    ultramodern::change_save_file(id, u8"online");
}

// RT64 presents only a picture that changed, and recompui's boxes and prompts are drawn (and take their keys) only with a
// present. A game that waits for the others changes nothing, so its boxes would never show, nor the prompt to quit it.
// (rt64-web 0e1b040 presents a frame it has already shown again once the game draws no more, but at a VI that changed.)
// The VI's gamma dither is in the comparison and in nothing RT64 draws; it is outside the game's memory too.
void draw_again() {
    constexpr uint32_t GAMMA_DITHER_ON = 0x4, GAMMA_DITHER_OFF = 0x8;  // OS_VI_GAMMA_DITHER_*
    static bool on = false;
    on = !on;
    osViSetSpecialFeatures(on ? GAMMA_DITHER_ON : GAMMA_DITHER_OFF);
}

netplay::Game make_game() {
    Hooks& h = hooks();
    netplay::Game g;
    g.id = u8_to_string(recomp::current_game_id());
    g.rdram_size = netplay::RDRAM_8MB;
    g.noise = h.noise;
    if (h.patch_state) {
        // One area more: the runtime's PI handles, then the patches' state, then the start of their code and their
        // other statics (each copy's own: what they draw, this PC's controllers).
        constexpr uint32_t PATCHES = 0x00801000u;  // recomp::patch_rdram_start, as an offset
        uint32_t end = PATCHES + std::min(h.patch_state, netplay::RDRAM_8MB + netplay::BUCKET_SIZE - PATCHES);
        g.rdram_size = netplay::RDRAM_8MB + netplay::BUCKET_SIZE;
        g.noise.push_back({{netplay::RDRAM_8MB, PATCHES}, -1, "the runtime's PI handles, below the patches"});
        g.noise.push_back({{end, g.rdram_size}, -1, "the patches' code and own statics, past their state"});
    }
    const char* file = std::getenv("MPNET_NOISE");
    if (file && *file) {
        std::string error;
        if (!netplay::load_noise_file(file, g.noise, error)) {
            std::fprintf(stderr, "[netplay] MPNET_NOISE: %s\n", error.c_str());
        }
    }
    g.dynamic_noise = h.dynamic_noise;
    g.identity = identity;
    // The host's options are the host's words: only the ones this game lists (hooks().options) reach the game.
    if (h.options) {
        g.apply_options = [](const std::vector<std::pair<std::string, std::string>>& given) {
            Hooks& hk = hooks();
            std::vector<Option> known = hk.options ? hk.options() : std::vector<Option>{};
            std::vector<std::pair<std::string, std::string>> take;
            for (const auto& kv : given) {
                bool listed = std::any_of(known.begin(), known.end(), [&](const Option& o) { return o.key == kv.first; });
                bool twice = std::any_of(take.begin(), take.end(), [&](const auto& t) { return t.first == kv.first; });
                if (listed && !twice) take.push_back(kv);
            }
            take_host_settings(take);
            if (hk.apply_options) hk.apply_options(take);
        };
    }
    g.save = own_save;
    g.use_save = play_on_save;
    g.turn_save = h.turn_save;
    g.restart = h.restart;
    g.window_aspect = mp_display_list::picture_aspect;
    g.outside = [] {
        const mp_prc_places now = mp_prc_places_now();
        netplay::Game::Outside out{now.build, now.exact, {}};
        for (const mp_prc_place& p : now.processes) {
            out.processes.push_back({p.key, p.entry, p.sp, p.calls, p.registers});
        }
        return out;
    };
    g.use_registers = [](const std::vector<netplay::Game::Outside::Process>& processes) {
        for (const auto& p : processes) mp_prc_place_set_registers(p.key, p.registers);
    };
    // the menu's boxes over the game (menu.h), and the game's own if it has them
    g.hold_screen = [hold = h.hold_screen](bool waiting) {
        mp_netplay_menu::hold(waiting);
        if (waiting) draw_again();
        if (hold) hold(waiting);
    };
    g.waiting = mp_netplay_menu::waiting;
    g.quitting = [] {
        if (!exited) return false;
        netplay::forget_match();  // who leaves isn't asked back
        return true;
    };
    g.show_message = [show = h.show_message](const std::string& title, const std::string& text) {
        mp_netplay_menu::message(title, text);
        if (show) show(title, text);
    };
    return g;
}

// How long the others wait for a player whose game closed.
uint32_t wait_ms() {
    netplay::Config c;
    netplay::test_settings_from_env(c);
    return c.wait_ms;
}

// The match is on: should this copy's game close now, the next one finds its way back by this.
void keep_way_back() {
    netplay::HandedMatch h;
    h.config = current->again();
    h.port = h.config.port;
    h.ip6 = current->local_addr6();
    h.forwarded = forward != nullptr;
    netplay::keep_match(recomp::get_config_path(), h, hosting ? match_save : std::vector<uint8_t>());
}

// No match any more, on or to come back to.
void match_ended() {
    phase = Phase::Off;  // the game plays on alone
    match_on = false;
    mp_prc_places_on(false);
    goes_on = false;
    match_save.clear();
    netplay::forget_match();
    drop_host_settings();
    mp_rewind::match_over();
    forward.reset();     // the router stops forwarding the port
}

void say_to_player(const std::string& title, const std::string& text) {
    mp_netplay_menu::message(title, text);
    if (hooks().show_message) hooks().show_message(title, text);
}

bool start() {
    std::unique_ptr<netplay::Lobby::Match> match;
    {
        std::lock_guard<std::mutex> lock(pending_mutex);
        match = std::move(pending);
    }
    if (!match) {
        netplay::Lobby::Match handed;
        std::string why;
        if (netplay::take_handed_match(handed, why)) {
            match = std::make_unique<netplay::Lobby::Match>(std::move(handed));
        } else if (!why.empty()) {
            std::fprintf(stderr, "[netplay] the match handed to this copy: %s\n", why.c_str());
            say_to_player("Online", "The match couldn't be joined: " + why);
            return false;
        }
    }
    if (const char* back = std::getenv("MPNET_RETURN"); !match && back && std::strcmp(back, "1") == 0) {
        // a test: back into the match this program's last copy was in, with nobody asked
        netplay::Lobby::Match last;
        std::string why = "there is none";
        auto found = netplay::find_match(recomp::get_config_path(), wait_ms());
        if (found && netplay::take_match(*found, last, why)) {
            match = std::make_unique<netplay::Lobby::Match>(std::move(last));
        } else {
            std::fprintf(stderr, "[netplay] MPNET_RETURN: no match to return to: %s\n", why.c_str());
        }
    }
    match_save.clear();
    party.clear();
    came_back = false;
    if (match) {
        new_save = match->new_save;
        match_save = std::move(match->save);
        hosting = match->config.role == netplay::Role::Host;
        came_back = match->config.again;
        current = std::make_unique<netplay::Session>(make_game(), match->config);
        current->use_socket(std::move(match->socket), std::move(match->drop));
        forward = std::move(match->forward);
    } else {
        std::string error;
        netplay::Config cfg = netplay::config_from_env(error);
        if (!error.empty()) {
            std::fprintf(stderr, "[netplay] %s\n", error.c_str());
        }
        if (cfg.role == netplay::Role::Off) {
            return false;
        }
        hosting = cfg.role == netplay::Role::Host;
        current = std::make_unique<netplay::Session>(make_game(), cfg);
    }
    if (!current->connect()) {
        std::fprintf(stderr, "[netplay] %s\n", current->error().c_str());
        if (match && current->refusal().empty()) {  // a refusal has its own message, with what differs
            say_to_player(came_back ? "The match is over" : "The match couldn't start", current->error() + ".");
        }
        current.reset();
        match_ended();
        return false;
    }
    mp_prc_places_on(true);
    goes_on = current->go_on();
    if (hosting || current->seat() > 0) keep_way_back();  // not a recording's
    if (came_back) {
        mp_netplay_menu::note(goes_on ? "Everyone is here. The party goes on from the start of its last turn."
                                      : "Everyone is here. The match starts again.");
    }
    if (const char* spec = std::getenv("MPNET_PADS"); spec && *spec) {
        std::string why;
        if (!pads.open(spec, current->seat(), why)) {
            std::fprintf(stderr, "[netplay] %s\n", why.c_str());
        }
    }
    if (const char* us = std::getenv("MPNET_FAST_US")) {
        fast_us = std::strtoll(us, nullptr, 10);
    }
    if (const char* no = std::getenv("MPNET_NO_PACE")) {
        paced = std::strcmp(no, "1") != 0;
    }
    return true;
}

// Takes the game back to its boot, whose first flush starts the match (Phase::Unset). Ends this game thread. False when
// the game can't start over.
bool start_over([[maybe_unused]] uint8_t* rdram) {
#ifdef LIBRECOMP_RESTART_GAME
    return recomp::restart_game(rdram, [] {
        mp_prc_end_all();
        // What was saved last reaches its file, and the player's own save is the game's again (own_save reads its file).
        ultramodern::change_save_file(u8"", recomp::current_game_id());
        current.reset();
        drop_host_settings();
        forward.reset();
        match_save.clear();
        party.clear();
        goes_on = false;
        pads = netplay::PadSource();
        repairs_seen = 0;
        agreed_age = 0;
        flushes = 0;
        match_on = false;
        phase = Phase::Unset;
    });
#else
    return false;
#endif
}

// The match in a new copy of the program, and this one quits.
bool relaunch_into(netplay::Lobby::Match match, std::string& why) {
    if (!netplay::hand_over(std::move(match), {"--game", recomp::current_mod_game_id()}, why)) {
        return false;
    }
    std::fflush(stdout);
    std::fflush(stderr);
    ultramodern::quit();
    return true;
}

// A player is back (Result::Again): the match goes on in a new session, over the same socket, from the game's boot, on
// the host's save of its last turn. Ends this game thread, unless the game can't start over: the match is over then.
void start_again(uint8_t* rdram) {
    netplay::Lobby::Match m;
    m.config = current->again();
    m.socket = current->take_socket();
    m.drop = netplay::late_packet;
    m.forward = std::move(forward);
    if (hosting) m.save = own_save();
    play_match(std::move(m));
    start_over(rdram);
    {
        std::lock_guard<std::mutex> lock(pending_mutex);
        pending.reset();
    }
    say_to_player("The match is over", "This game couldn't start again for it.");
}

// The match start_over couldn't take the game back for: a new copy plays it, or the player hears why not.
void relaunch_pending() {
    std::unique_ptr<netplay::Lobby::Match> match;
    {
        std::lock_guard<std::mutex> lock(pending_mutex);
        match = std::move(pending);
    }
    std::string why;
    if (match && !relaunch_into(std::move(*match), why)) {
        std::fprintf(stderr, "[netplay] the match can't start: %s\n", why.c_str());
        say_to_player("Online", "The match couldn't start: " + why);
    }
}

// MPNET_RESTART_AT=N[xK]: a test. The game starts over N flushes after its boot, K times (1), and connects only on the
// boot after the last.
struct RestartTest {
    uint32_t at = 0, left = 0;
    RestartTest() {
        if (const char* s = std::getenv("MPNET_RESTART_AT")) {
            left = 1;
            if (std::sscanf(s, "%ux%u", &at, &left) < 1) left = 0;
        }
    }
};
RestartTest& restart_test() {
    static RestartTest t;
    return t;
}

#ifdef MP_ROLLBACK_PROOF
// The rollback proof (rollback_proof.h): the checker's view of the game, and MPNET_PADS's pads on controller 1.
mp_rollback::Setup rollback_setup() {
    netplay::Game game = make_game();
    mp_rollback::Setup s;
    s.rdram_size = game.rdram_size;
    s.noise = game.noise;
    s.dynamic_noise = game.dynamic_noise;
    if (const char* spec = std::getenv("MPNET_PADS"); spec && *spec) {
        std::string why;
        if (pads.open(spec, 0, why)) {
            s.pads = [](uint32_t frame, uint32_t* io) {
                io[1] = io[2] = pads.pad(frame);
                io[1 + netplay::PORTS * netplay::READS] = 0;
            };
        } else {
            std::fprintf(stderr, "[rollback] %s\n", why.c_str());
        }
    }
    return s;
}
#endif

}  // namespace

Hooks& hooks() {
    static Hooks h;
    return h;
}

Option setting_option(const std::string& key) {
    Option out{key, key, ""};
    if (const recomp::config::Config* config = config_with(key)) {
        out.name = config->get_option(key).name;
        const auto value = config->get_option_value(key);
        if (const uint32_t* chosen = std::get_if<uint32_t>(&value)) out.value = std::to_string(*chosen);
    }
    return out;
}

netplay::Session* session() { return current.get(); }

bool match_on_now() {
    return match_on;
}

bool playing() {
#ifdef MP_ROLLBACK_PROOF
    if (mp_rollback::on()) return true;
#endif
    return current != nullptr && current->error().empty();
}

uint32_t facts_age() { return phase == Phase::On && current ? agreed_age : 0; }

void register_game() {
    is_registered = true;
#ifdef LIBRECOMP_RESTART_GAME
    if (netplay::online_menu_on() || restart_test().left) {
        recomp::allow_restarts();  // before the game starts: the runtime keeps its boot
        restarts_kept = true;
    }
#endif
}
bool registered() { return is_registered; }

void set_extra_save(std::function<std::vector<uint8_t>()> take, std::function<void(const std::vector<uint8_t>&)> use,
    std::function<std::vector<uint8_t>()> take_match) {
    extra_take = std::move(take);
    extra_use = std::move(use);
    extra_take_match = std::move(take_match);
}

void keep_rom_code() {
    if (!kept_rom_code) kept_rom_code = rom_code();
}

netplay::GameSet identity_before_start(const std::string& mod_game_id) { return identity_of(mod_game_id, false); }

void play_match(netplay::Lobby::Match match) {
    std::lock_guard<std::mutex> lock(pending_mutex);
    pending = std::make_unique<netplay::Lobby::Match>(std::move(match));
    mp_rewind::not_this_game();
}

bool restart_into_match(netplay::Lobby::Match match, std::string& why) {
    if (match_on) {
        why = "a match is on";
        return false;
    }
#ifdef LIBRECOMP_RESTART_GAME
    if (is_registered && restarts_kept) {
        play_match(std::move(match));
        start_over_asked = true;
        return true;
    }
#endif
    return relaunch_into(std::move(match), why);
}

}  // namespace mp_netplay

// src/match_settings.h: the host's in a match, else the player's own.
uint32_t mp_match_setting(const std::string& key, uint32_t own) {
    using namespace mp_netplay;
    if (!host_settings_on) return own;
    std::lock_guard<std::mutex> lock(host_settings_mutex);
    for (const auto& [k, value] : host_settings) {
        if (k == key) return value;
    }
    return own;
}

// void mp_netplay_turn_saved(const u32* party, u32 size): engine_native.h.
extern "C" void mp_netplay_turn_saved(uint8_t* rdram, recomp_context* ctx) {
    using namespace mp_netplay;
    gpr from = ctx->r4;
    uint32_t size = uint32_t(ctx->r5) & ~3u;
    if (phase != Phase::On || !playing() || !hosting || size > PARTY_MOST) return;
    std::vector<uint8_t> now;
    for (uint32_t i = 0; i < size; i++) now.push_back(MEM_BU(i, from));
    // Waits until what the game has saved is in its file.
    ultramodern::change_save_file(recomp::current_game_id(), u8"online");
    match_save = save_now(false, true);
    if (size) match_save = netplay::join_party(match_save, now);
    current->turn_saved(size != 0);
    keep_way_back();
}

// void mp_netplay_turn_add(u32 at, const void* bytes, u32 size): engine_native.h.
extern "C" void mp_netplay_turn_add(uint8_t* rdram, recomp_context* ctx) {
    using namespace mp_netplay;
    uint32_t at = uint32_t(ctx->r4), size = uint32_t(ctx->r6);
    gpr from = ctx->r5;
    if (phase != Phase::On || !playing() || !hosting || size > PARTY_MOST) return;
    std::vector<uint8_t> now;
    for (uint32_t i = 0; i < size; i++) now.push_back(MEM_BU(i, from));
    // Not Session::turn_saved: the turn is the same one, and the times the match may start again in it count on.
    if (netplay::add_to_party(match_save, at, now)) keep_way_back();
}

// u32 mp_netplay_go_on(u32* party, u32 size): engine_native.h.
extern "C" void mp_netplay_go_on(uint8_t* rdram, recomp_context* ctx) {
    using namespace mp_netplay;
    gpr to = ctx->r4;
    uint32_t size = uint32_t(ctx->r5);
    bool yes = playing() && goes_on && size != 0 && size == party.size();
    for (uint32_t i = 0; yes && i < size; i++) MEM_B(i, to) = int8_t(party[i]);
    _return<uint32_t>(ctx, yes ? 1 : 0);
}

uint32_t mp_match_number() {
    return mp_netplay::host_settings_taken;
}

// u32 mp_netplay_flush(u32* io): engine_native.h.
extern "C" void mp_netplay_flush(uint8_t* rdram, recomp_context* ctx) {
    using namespace mp_netplay;
    gpr io = ctx->r4;
    flushes++;
    if (RestartTest& test = restart_test(); test.left) {
        if (flushes >= test.at) {
            test.left--;
            std::fprintf(stderr, "[netplay] test: the game starts over (%u left)\n", test.left);
            start_over(rdram);
        }
        _return<uint32_t>(ctx, 0);
        return;
    }
    if (start_over_asked.exchange(false)) {
        start_over(rdram);  // doesn't return, unless the runtime didn't keep the boot
        relaunch_pending();
    }

#ifdef MP_ROLLBACK_PROOF
    if (mp_rollback::on()) {
        mp_rollback::flush(rdram, ctx, uint32_t(io), rollback_setup);
        _return<uint32_t>(ctx, 1);
        return;
    }
#endif
    if (phase == Phase::Unset) {
        phase = start() ? Phase::On : Phase::Off;
        match_on = phase == Phase::On;
    }
    if (phase != Phase::On || !current) {
        // MPNET_ONLINE_AT=N: a test. Online play's screen opens N flushes after the game's boot, as its menu opens it.
        static uint32_t online_at = [] {
            const char* s = std::getenv("MPNET_ONLINE_AT");
            return s ? uint32_t(std::strtoul(s, nullptr, 10)) : 0u;
        }();
        if (online_at && flushes >= online_at) {
            online_at = 0;
            std::fprintf(stderr, "[netplay] test: online play's screen %s\n",
                         mp_netplay_menu::show_room() ? "opens" : "can't open");
        }
        mp_rewind::frame(rdram);
        _return<uint32_t>(ctx, 0);
        return;
    }
    netplay::Inputs local, agreed;
    local.facts = uint32_t(MEM_W(0, io));
    for (int p = 0; p < netplay::PORTS; p++) {
        for (int r = 0; r < netplay::READS; r++) {
            local.pads[p][r] = uint32_t(MEM_W((1 + p * netplay::READS + r) * 4, io));
        }
        local.err[p] = uint32_t(MEM_W((1 + netplay::PORTS * netplay::READS + p) * 4, io));
    }
    if (pads.active()) {
        local.pads[0][0] = local.pads[0][1] = pads.pad(current->frame_number() + uint32_t(current->delay()));
        local.err[0] = 0;
    }
    if (static const uint32_t close_at = [] {
            // MPNET_CLOSE_AT=N: a test. This copy ends as a crash ends it at frame N of the match's first start.
            const char* s = std::getenv("MPNET_CLOSE_AT");
            return s ? uint32_t(std::strtoul(s, nullptr, 10)) : 0u;
        }();
        close_at && !came_back && current->frame_number() >= close_at) {
        std::fprintf(stderr, "[netplay] test: this copy closes\n");
        std::fflush(stderr);
        std::_Exit(9);
    }
    netplay::Result result = current->frame(rdram, local, agreed);
    move_clock((paced ? current->pace_us() : 0) - fast_us);
    if (result == netplay::Result::Again) {
        start_again(rdram);  // doesn't return, unless the match is over
    }
    if (result == netplay::Result::Again || result == netplay::Result::Ended) {
        match_ended();
        _return<uint32_t>(ctx, 0);
        return;
    }
    if (result == netplay::Result::Restarted) {
        mp_netplay_menu::note("The games differed, so the match went back to the start of the turn.");
    }
    uint32_t repairs = current->stats().repairs_ok;
    if (repairs != repairs_seen) {
        repairs_seen = repairs;
        mp_netplay_menu::note("The games differed for a moment, and were mended.");
    }
    agreed_age = agreed.age;
    MEM_W(0, io) = int32_t(agreed.facts);
    for (int p = 0; p < netplay::PORTS; p++) {
        for (int r = 0; r < netplay::READS; r++) {
            MEM_W((1 + p * netplay::READS + r) * 4, io) = int32_t(agreed.pads[p][r]);
        }
        MEM_W((1 + netplay::PORTS * netplay::READS + p) * 4, io) = int32_t(agreed.err[p]);
    }
    _return<uint32_t>(ctx, result == netplay::Result::Restarted ? 2 : 1);
}

// f32 mp_play_aspect_ratio(void): the window shape the game plays by, for a game's patch whose result stays in the
// game's memory (a camera's clamp, a stage's width, what is loaded or hidden past 4:3): in a match the one every copy
// agreed at connect (the widest window in the room, Session::play_aspect), the same float everywhere, so that windows
// of different shapes keep the same game; out of one, the window's own, as mp_aspect_ratio. A patch that only draws
// (a scissor, a viewport, a list's command) reads mp_aspect_ratio, the window's, so that each player's picture still
// fills their own window. docs/netplay.md lists every reader of either.
extern "C" void mp_play_aspect_ratio(uint8_t* rdram, recomp_context* ctx) {
    _return(ctx, mp_display_list::play_aspect());
}

// mp_display_list::play_aspect's match aspect, for the engine's own play readers (src/hud.cpp's sprite drop bounds),
// set as the program starts: a game that doesn't build this file plays by its picture's.
namespace {
const bool play_aspect_source_set = (mp_display_list::set_play_aspect_source([] {
                                         netplay::Session* s = mp_netplay::session();
                                         return s ? s->play_aspect() : 0.0f;
                                     }),
                                     true);
}
