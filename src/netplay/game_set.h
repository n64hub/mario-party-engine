// The game set: everything that must be the same on every copy for them to play in step, as short codes, checked when
// a player connects. A copy whose set differs from the host's is refused, with a line for each thing that differs.
//
//   program    the game program (a code of its file): another build plays differently
//   ROM        the ROM (a code of its bytes; only the code ever leaves this computer)
//   mod <id>   each turned-on mod, in load order: its version and a code of its files and its options
//   setting    any other setting that changes the game's memory and that each player keeps their own of
//   option     a play option the host's choice of applies for the match (Board Movement, Map Scrolling,
//              Character Models, Input Lag): never refused, the guest plays with the host's
//
// From drwienerful's mario-party-netplay-handover (native/mp3_netplay/gameset.c), Copyright (C) 2026 drwienerful,
// GPL-3.0-or-later.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace netplay {

enum class ItemKind : uint8_t { Program = 1, Rom = 2, Mod = 3, Setting = 4, Option = 5 };

struct GameItem {
    ItemKind kind = ItemKind::Program;
    std::string id;       // mod id, setting or option key ("" for the program and the ROM)
    std::string version;  // program or mod version, setting or option value
    std::array<uint8_t, 16> code{};  // the first 16 bytes of a SHA-256 (all 0: none)
    // The name shown to a player ("Board Movement"); id when empty.
    std::string name;
};

using GameSet = std::vector<GameItem>;

// The items on the wire, and back. False when the bytes are not a game set.
std::vector<uint8_t> encode_set(const GameSet& set);
bool decode_set(const uint8_t* data, size_t size, GameSet& out);

// What differs between the host's set and a guest's, one line each, written for `you` (the guest reading it: "You
// have ...") or for the host about player n ("Player 2 has ..."). Options never count: the host's apply. A ROM in
// neither set doesn't either: a room's sets have none (engine_native.h's identity_before_start).
std::vector<std::string> set_differences(const GameSet& host, const GameSet& guest, bool you, int player);

// The host's options (kind Option), as key=value lines.
std::vector<std::pair<std::string, std::string>> set_options(const GameSet& set);

}  // namespace netplay
