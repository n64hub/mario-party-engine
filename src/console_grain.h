// Console Grain on the Graphics tab (console_grain.cpp says what it does).

#pragma once

#include "librecomp/config.hpp"

namespace mp_console_grain {
    // Adds it to a game's Graphics tab, after RecompFrontend's options.
    void add(recomp::config::Config& graphics);
}
