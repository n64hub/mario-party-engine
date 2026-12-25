// Background Colors on the Graphics tab, and the full colors of the backgrounds' tiles that it draws
// (background_colors.cpp says what it does).

#pragma once

#include <cstdint>

#include "librecomp/config.hpp"

namespace mp_background_colors {
    // Adds it to a game's Graphics tab, after RecompFrontend's options.
    void add(recomp::config::Config& graphics);
}

// A tile's colors as its picture stores them: brightness (y) for each pixel, and color (u, v, 128 for none) for each
// step_x x step_y pixels, a row 64 / step_x of them. Signed and wider than a byte, as the decoder's own samples are: a
// pattern may take one past 0 or 255, and the color made of it is cut to a byte only at the end.
struct MpBackgroundTile {
    static constexpr int WIDTH = 64;
    static constexpr int HEIGHT = 48;
    int32_t step_x;
    int32_t step_y;
    int16_t y[HEIGHT * WIDTH];
    int16_t u[HEIGHT * WIDTH / 2];
    int16_t v[HEIGHT * WIDTH / 2];
};

extern "C" {
// Whether Background Colors is Full Color.
int mp_background_colors_on(void);
// Keeps a tile's colors under the hash of its pixels (background_tiles.cpp's), for as long as the program runs.
void mp_background_colors_keep(uint64_t pixels, const MpBackgroundTile* tile);
// The colors kept for a tile's pixels, or null. What it returns is never changed or freed.
const MpBackgroundTile* mp_background_colors_find(uint64_t pixels);
}
