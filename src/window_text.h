// Message Box Text on the General tab (window_text.cpp says what it does).

#pragma once

#include "librecomp/config.hpp"

namespace mp_window_text {
    // Adds it to a game's General tab, after its own options.
    void add(recomp::config::Config& general);
}
