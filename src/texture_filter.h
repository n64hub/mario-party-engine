// Texture Filtering's default, Nearest in every game (texture_filter.cpp says how).

#pragma once

#include "librecomp/config.hpp"

namespace mp_texture_filter {
    // Makes Nearest the default of RecompFrontend's Texture Filtering, on a game's Graphics tab once it is created and
    // before recompui::config::finalize() loads the saved settings.
    void default_nearest(recomp::config::Config& graphics);
}
