// Input Lag on the Graphics tab (input_lag.cpp says what it does).

#pragma once

#include "librecomp/config.hpp"

namespace mp_input_lag {
    // Adds it to a game's Graphics tab, after RecompFrontend's options. Desktop builds only.
    void add(recomp::config::Config& graphics);
}
