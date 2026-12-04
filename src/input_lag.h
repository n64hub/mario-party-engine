// Input Lag on the Graphics tab (input_lag.cpp says what it does).

#pragma once

#include "librecomp/config.hpp"

namespace mp_input_lag {
    // Adds it to a game's Graphics tab, after RecompFrontend's options.
    void add(recomp::config::Config& graphics);
}

// What a game's us.toml hook asks, on the game's graphics thread: 1 when the option is Reduced.
extern "C" int mp_input_lag_reduced(void);
