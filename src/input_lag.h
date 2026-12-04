// Input Lag on the Graphics tab (input_lag.cpp says what it does).

#pragma once

#include "librecomp/config.hpp"

namespace mp_input_lag {
    // Adds it to a game's Graphics tab, after RecompFrontend's options. Desktop builds only.
    void add(recomp::config::Config& graphics);
}

// Whether a game's graphics thread swaps a frame in as soon as it is drawn: a game's us.toml hook asks it at its loop's
// retrace wait. Never on a page.
extern "C" int mp_input_lag_reduced(void);
