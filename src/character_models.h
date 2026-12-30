// Character Models, an option on the General tab (character_models.cpp says what it does).

#pragma once

#include "librecomp/config.hpp"

namespace mp_character_models {
    // Adds it to a game's General tab, after its own options. A game adds it once it draws the high detail models.
    void add(recomp::config::Config& general);

    // Whether the option is High Detail, the default.
    bool high();

    // Whether a match has begun since the last call: the game then takes high() anew for the scene it is in, on every
    // copy alike, where a change of the player's own waits for the next scene.
    bool match_began();
}
