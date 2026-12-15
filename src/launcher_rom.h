// A ROM given on the command line by a launcher (launcher_rom.cpp says how it is taken).

#pragma once

#include <string>

namespace mp_launcher_rom {
    // Takes the ROM named by --rom=<path> (or --rom <path>) on the command line as the game's own copy, as the
    // launcher menu's Select ROM does, so a launcher that has the player's ROM starts the game with it and the menu
    // offers Start Game. A wrong file is refused as Select ROM refuses it, with the reason on stderr, and the menu asks
    // for one as before. Without --rom it does nothing. A game's main calls it once, after registering its games.
    void import(int argc, char** argv, const std::u8string& game_id);
}
