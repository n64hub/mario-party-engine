// Texture Filtering on the Graphics tab (texture_filter.cpp says what it does).

#pragma once

#include "librecomp/config.hpp"

namespace mp_texture_filter {
    // Adds it to a game's Graphics tab, after RecompFrontend's options.
    void add(recomp::config::Config& graphics);
}
