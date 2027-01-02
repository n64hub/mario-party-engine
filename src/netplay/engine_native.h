// What a game adds to the engine's netplay (engine_native.cpp): its own part of netplay::Game. The engine fills in
// the rest: the game's id and RDRAM, the game check's program, ROM and mods, and the save every copy plays on.
//
// A game hooks in with two things:
// - its C++ fills mp_netplay::hooks() before its first frame (the noise list, its play options, the turn save and
//   the restart, the held screen, a message box);
// - its patch calls the native from the game's once-a-frame pad flush, and its syms.ld lists the native:
//
//       extern u32 prc_zero_dead_stack;            // patches/process.c
//       u32 io[13];                                // facts, reads[4 ports][2], err[4 ports]
//       io[0] = this frame's facts; io[1 + c * 2 + r] = local controller c's read r; io[9 + c] = its error;
//       if (mp_netplay_flush(io)) {                // 0: netplay is off; io is as it was
//           prc_zero_dead_stack = 1;               // the agreed frame: by game port now
//           ... use io[1 + port * 2 + r], io[9 + port] and the agreed facts io[0]
//       }
//
//   It returns 1 for a frame of the match and 2 for the first frame after a restart (hooks().restart has run).
//   Once the match ends it returns 0 again and the game plays on alone.
//
// - so that a player whose game closed can return (docs/netplay.md, A player's return), its patch also calls
//
//       mp_netplay_turn_saved(party, size);    // the start of a turn: all the game needs to go on from there
//       if (mp_netplay_go_on(party, size)) {   // after a boot's first flush: the match goes on, with that party
//           ... take it up and go to its board, past the title and the menus
//       }
//
//   party is the game's own (what it would save of a party, packed its way), a whole number of words and at most 64 KB;
//   it travels with the host's save and is in nobody's save file, so a party its players chose not to save stays
//   unsaved. turn_saved is called on every copy, and does nothing outside a match; with size 0 once the game is back in
//   its menus, with no party to go on with: the match would start again from its beginning, on the save as it is.
//   What the turn is to keep of a try that is played anew (the minigame its roulette landed on, so that it isn't drawn
//   again) goes in with mp_netplay_turn_add(at, bytes, size), over the same bytes of the party turn_saved had: still
//   the same turn, so it doesn't count as a new one (MAX_RETURNS). Nothing without a party, or past its end.
//   go_on fills party in and gives 1, the same on every copy from the match's start to its end, so the patch acts on it
//   once, at its boot; it is 0, and party as it was, when the match starts again from its beginning.
//
// and, once its hooks are filled, it calls register_game(): the game then has online play (menu.h), whose room hands
// the match to the native with play_match(). Without a match from the menu, the native takes one handed over by the
// copy before it (restart_into_match), or else from the environment (MPNET_*, the test harness's way); with none it
// returns 0 and does nothing.
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "lobby.h"
#include "netplay.h"

namespace mp_netplay {

struct Option {
    std::string key;    // the config option's id
    std::string name;   // as the player sees it ("Board Movement")
    std::string value;  // the host's applies for the match
};

struct Hooks {
    std::vector<netplay::NoiseRange> noise;  // with MPNET_NOISE, that file's ranges are added
    // Bytes of game state the game's patches keep at the start of their own memory (the runtime's patch_rdram_start,
    // 0x80801000, past the 8 MB): statics two copies must share, which the patches' linker script puts first (a
    // section of this size). The checker covers them and a repair mends them; without this a difference there came
    // back after every repair, which copied only the 8 MB. 0: none. At most 0x7000 (the 32 KB area past the 8 MB).
    uint32_t patch_state = 0;
    std::function<void(const uint8_t* rdram, std::vector<netplay::Range>& dynamic, uint32_t& noise_mask)> dynamic_noise;
    // The play options a match uses the host's of (they are never a reason to refuse), and taking them up. A guest's
    // apply_options gets only keys options() lists, each once; their values are the host's words, so it takes a value
    // only when it is one that option can have.
    std::function<std::vector<Option>()> options;
    std::function<void(const std::vector<std::pair<std::string, std::string>>&)> apply_options;
    // Settings two copies must share to stay in step (key, value): a copy whose differ is refused. For one no match can
    // give everybody the host's of; the rest go in options (setting_option).
    std::function<std::vector<std::pair<std::string, std::string>>()> settings;
    std::function<std::vector<uint8_t>()> turn_save;
    // On a guest the bytes are the host's (up to 1 MB): restart checks they are a turn save of this game (its size
    // first) before it copies any of them into the game's memory, and copies none when they aren't.
    std::function<void(const std::vector<uint8_t>&)> restart;
    std::function<void(bool waiting)> hold_screen;
    std::function<void(const std::string& title, const std::string& text)> show_message;
};

Hooks& hooks();

// A choice on the General or Graphics tab that changes what the game computes, for hooks().options: everyone in a match
// plays by the host's. The code that reads it asks mp_match_setting (src/match_settings.h), which gives the host's from
// the match's start to its end, on the host too, and the player's own again after it. Nothing is written to the
// player's own settings, and one changed during a match waits for its end.
Option setting_option(const std::string& key);

// The match's session (null when netplay is off): the seat, the stats, error() once it ended, for a menu.
netplay::Session* session();

// Whether the game plays by agreed inputs now: in a match that hasn't ended, or in the rollback proof (a test build's:
// rollback_proof.h).
bool playing();

// Whether a match is on, connected and not ended, from any thread.
bool match_on_now();

// How many frames before this one the agreed facts mp_netplay_flush last gave were taken (netplay::Inputs::age): the
// same on every copy. A game's patch that asks whether something started after the facts were taken counts back by
// this, not by Session::delay (this copy's own). 0 with no match.
uint32_t facts_age();

// The game takes part in online play: it has online play's screen (menu.h). After hooks() is filled.
void register_game();
bool registered();

// A program's own files that must travel with the save (a build with several games in it keeps some of its own, say:
// docs/netplay.md, Saves over the network). The host's take() goes after the game's save (netplay::join_save; nothing
// on a new save), and every copy, the host too, gets the host's bytes in use() before the game reads its save: empty
// when none came. use() keeps them for the match only, never over the player's own files. take_match() gives them as the
// match has them now (what its players picked in a party's setup, say), for a match that goes on from its latest turn
// (mp_netplay_turn_saved); without it that match gets take()'s again. Before the first frame; not a Hooks member, so
// that a game built against an older engine's Hooks still links with this one.
void set_extra_save(std::function<std::vector<uint8_t>()> take, std::function<void(const std::vector<uint8_t>&)> use,
    std::function<std::vector<uint8_t>()> take_match = {});

// For a program that changes its ROM as it runs (one that adds other games' files to it, say), called just before it
// does: from here on the game check compares the ROM as it is now. Without it a copy that has played, which goes on in
// the program it runs in, has another ROM than one just opened, and the player who comes back to the match
// (docs/netplay.md, A player's return) is refused.
void keep_rom_code();

// The game check before the game has started (in a room opened from a launcher): the program, the mods that are on for
// mod_game_id, the settings and the options. Not the ROM, which isn't loaded yet (its hash is the program's, and the
// match checks it again at connect).
netplay::GameSet identity_before_start(const std::string& mod_game_id);

// The match the room started: the game's first flush connects it (Session::use_socket, connect).
void play_match(netplay::Lobby::Match match);

// The match a room inside the running game started (a game whose own menus have Online): every copy starts the game
// again into it, so that all play it from the same state however long each played before. Any thread.
//   - Where the runtime can take a running game back to its boot (recomp::restart_game), the game starts over in place,
//     in the same window, at its next flush, and that boot's first flush connects the match.
//   - Otherwise this hands the match to a new copy of the program, started with --game <this game> on the match's port
//     (relaunch.h), and quits this one; the new copy's first flush takes the match and connects it.
// False, with why, in a match, or if the new copy couldn't be started (a page can't: relaunch.h): the match is closed
// and this copy plays on.
bool restart_into_match(netplay::Lobby::Match match, std::string& why);

}  // namespace mp_netplay
