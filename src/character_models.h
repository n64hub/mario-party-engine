// Character Models, an option on the General tab (character_models.cpp says what it does).

#pragma once

#include "librecomp/config.hpp"

namespace mp_character_models {
    // Adds it to a game's General tab, after its own options. A game adds it once it draws the high detail models.
    void add(recomp::config::Config& general);

    // Whether the option is High Detail, the default.
    bool high();
}
