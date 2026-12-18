// The aspect ratio a game's picture is drawn at, for a patch that has to know how far past 4:3 the window shows: the
// window's when Aspect Ratio is Expand, where RT64 widens the 3D to it, and 4:3 when it is Original or the window is
// narrower. Manual is taken as the window's too: RT64 draws no wider than the window, and a patch that allows for more
// than is drawn only keeps a little more inside it.
//
// A board's camera is one: each game keeps the camera where a 320x240 picture stays on the board's map, and the map
// ends there, so a wider picture showed black past it (Mario Party's patches/background.c). So is a scene drawn no
// wider than an aspect past 4:3 (src/hud.cpp's picture_short_half), which stops short of the window's edges only when
// the window is wider than that.
//
// In online play the window's shape is each player's own, so a patch whose result stays in the game's memory (a
// camera's clamp, a stage's width, what is loaded or hidden past 4:3) reads mp_play_aspect_ratio instead
// (src/netplay/engine_native.cpp), the one shape every copy in the match agreed; mp_aspect_ratio is for a patch that
// only draws. docs/netplay.md, Window shapes in a match, lists every reader of each.

#include <algorithm>

#include "recomp.h"
#include "librecomp/helpers.hpp"
#include "recompui/recompui.h"
#include "ultramodern/config.hpp"
#include "display_list.h"

float mp_display_list::picture_aspect() {
    constexpr float ORIGINAL = 4.0f / 3.0f;
    int width = 0;
    int height = 0;
    float aspect = ORIGINAL;

    if (ultramodern::renderer::get_graphics_config().ar_option != ultramodern::renderer::AspectRatio::Original) {
        recompui::get_window_size(width, height);
        if ((width > 0) && (height > 0)) {
            aspect = std::max(static_cast<float>(width) / height, ORIGINAL);
        }
    }
    return aspect;
}

namespace {
    // The match's play aspect, 0 out of one: set by src/netplay/engine_native.cpp for a game that takes part in online
    // play, which a game without it doesn't build.
    float (*play_source)() = nullptr;
}

void mp_display_list::set_play_aspect_source(float (*source)()) {
    play_source = source;
}

float mp_display_list::play_aspect() {
    float play = (play_source != nullptr) ? play_source() : 0.0f;
    return (play > 0.0f) ? play : picture_aspect();
}

// mp_aspect_ratio(): the picture's width over its height, 4:3 at least.
extern "C" void mp_aspect_ratio(uint8_t* rdram, recomp_context* ctx) {
    _return(ctx, mp_display_list::picture_aspect());
}

// mp_picture_widening(): how many times wider than 4:3 the picture is, 1 at 4:3 or narrower. For a game's hook that
// stretches a reach the game sized for 4:3 sideways, as Mario Party 3's Cheep Cheep Chase shows its course's pieces
// and props only once they come within a distance of the camera that ends just past 4:3's sides.
extern "C" float mp_picture_widening() {
    return mp_display_list::picture_aspect() / (4.0f / 3.0f);
}

// mp_hud_share(): how far toward the window's sides RT64 draws what is placed from an origin (G_EX_ORIGIN_*) under the
// HUD placement, from 0, all at the window's centre, to 1, at its sides: its extAspectPercentage, which the runtime sets
// from the HUD placement (Original none, 16:9 as far as 16:9's sides, Full the window's). For a game's patch to pass to
// camera_view_hud_share.
extern "C" void mp_hud_share(uint8_t* rdram, recomp_context* ctx) {
    constexpr float ORIGINAL = 4.0f / 3.0f;
    const float past = mp_display_list::picture_aspect() - ORIGINAL;
    float share = 0.0f;

    switch (ultramodern::renderer::get_graphics_config().hr_option) {
    case ultramodern::renderer::HUDRatioMode::Full:
        share = 1.0f;
        break;
    case ultramodern::renderer::HUDRatioMode::Clamp16x9:
        if (past > 0.0f) {
            share = std::clamp((16.0f / 9.0f - ORIGINAL) / past, 0.0f, 1.0f);
        }
        break;
    case ultramodern::renderer::HUDRatioMode::Original:
    default:
        break;
    }
    _return(ctx, share);
}
