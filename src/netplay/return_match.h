// The way back into a match for a player whose game closed in the middle of it (docs/netplay.md, A player's return).
//
// While a match is on, a small file beside the game's settings, online_match_<port>.match, holds what the next copy of
// the program needs to take this player's place again: match_text's line (relaunch.h) with the seat's secret
// (Session::again), and the host's also the save the match goes on with. Its time is set anew every few seconds, so it
// says when the game was last there: a file that is not removed and no longer renewed is a game that closed without
// saying goodbye. The match's end removes it, and so does a player who leaves.
//
// The secret in it is what proves the seat is this player's: the file is for this user alone, and is gone with the
// match. A page keeps none (it has no port to come back on).
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "relaunch.h"

namespace netplay {

// The match is on: writes its file in `dir` (whole, or not at all) in place of any this program had, and keeps it
// renewed. `save`: the host's, a guest's is empty.
void keep_match(const std::filesystem::path& dir, const HandedMatch& match, const std::vector<uint8_t>& save);
// The match is over for this copy, or its way back didn't work: the file goes. Any thread.
void forget_match();

struct ReturnMatch {
    std::filesystem::path file;
    HandedMatch match;
    std::vector<uint8_t> save;
    int64_t left_ms = 0;  // before the others stop waiting, about
};
// The match a game that closed was in, when the others may still wait (wait_ms from its last sign: Config::wait_ms):
// the latest, if there are more. Not one a running copy is playing (it has the port). Files past their time are removed.
std::optional<ReturnMatch> find_match(const std::filesystem::path& dir, uint32_t wait_ms);
// Takes it up, for the game's first frame. Its file stays until the match is on (keep_match) or is not to be
// (forget_match), so a game that closes again before that can still come back.
bool take_match(const ReturnMatch& r, Lobby::Match& out, std::string& why);

}  // namespace netplay
