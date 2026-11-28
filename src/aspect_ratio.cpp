// The aspect ratio a game's picture is drawn at, for a patch that has to know how far past 4:3 the window shows: the
// window's when Aspect Ratio is Expand, where RT64 widens the 3D to it, and 4:3 when it is Original or the window is
// narrower. Manual is taken as the window's too: RT64 draws no wider than the window, and a patch that allows for more
// than is drawn only keeps a little more inside it.
//
// A board's camera is one: each game keeps the camera where a 320x240 picture stays on the board's map, and the map
// ends there, so a wider picture showed black past it (Mario Party's patches/background.c). So is a scene drawn no
// wider than an aspect past 4:3 (src/hud.cpp's picture_short_half), which stops short of the window's edges only when
// the window is wider than that.

#include <algorithm>
#include <cmath>
#include <cstring>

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

// mp_aspect_ratio(): the picture's width over its height, 4:3 at least.
extern "C" void mp_aspect_ratio(uint8_t* rdram, recomp_context* ctx) {
    _return(ctx, mp_display_list::picture_aspect());
}

// A camera's cull past 4:3. The engine draws a model's grid cell only where one of its corners lies in a triangle on
// the ground, seen from above: its apex a little behind the camera, along its yaw, its sides at the yaw plus and minus
// half the field of view, the vertical one, and as long as the camera's record says. That is as far as a 4:3 picture
// reaches, so a wider picture showed black where a cell past it wasn't drawn: Mario Party 3's Cheep Cheep Chase, its
// walls, floor and water. A wider picture is the 4:3 one stretched sideways, across the camera's yaw, by aspect / (4/3),
// and so is the triangle that holds it: each side's angle from atan(tan(fov/2)) to atan(k * tan(fov/2)) and its length
// L to L * sqrt(cos^2 + k^2 * sin^2) of the old angle, so its far corners reach as far past the window's as they did
// past 4:3's. mp_cull_widen() writes both into the record the draw reads, and mp_cull_restore() puts them back when the
// draw is done, as the game writes the record once a frame and reads it for other things too. A game's hooks call them
// at the start and end of its draw of a model's cells, with the address of the record's field of view, the length after.
namespace {
    uint32_t cull_address = 0;
    uint32_t cull_words[2] = {};
    bool cull_saved = false;

    float word_float(uint32_t word) {
        float value;
        std::memcpy(&value, &word, sizeof(value));
        return value;
    }

    uint32_t float_word(float value) {
        uint32_t word;
        std::memcpy(&word, &value, sizeof(word));
        return word;
    }
}

// mp_cull_widen(fov): the field of view (degrees) and the length after it, floats in RDRAM, of a camera's cull,
// widened to the picture's.
extern "C" void mp_cull_widen(uint8_t* rdram, gpr fov_address) {
    constexpr float ORIGINAL = 4.0f / 3.0f;
    constexpr float RADIANS = 3.14159265f / 180.0f;
    constexpr float WIDEST = 170.0f;
    float aspect = mp_display_list::picture_aspect();
    cull_address = (uint32_t)fov_address;
    cull_words[0] = MEM_W(0, fov_address);
    cull_words[1] = MEM_W(4, fov_address);
    cull_saved = true;

    float fov = word_float(cull_words[0]);
    float length = word_float(cull_words[1]);
    if ((aspect <= ORIGINAL) || !(fov > 0.0f) || (fov >= WIDEST)) {
        return;
    }
    float k = aspect / ORIGINAL;
    float half = fov / 2.0f * RADIANS;
    float widened = std::min(2.0f * std::atan(k * std::tan(half)) / RADIANS, WIDEST);
    float c = std::cos(half);
    float s = std::sin(half);
    MEM_W(0, fov_address) = float_word(widened);
    MEM_W(4, fov_address) = float_word(length * std::sqrt(c * c + k * k * s * s));
}

// mp_cull_restore(): the field of view and length mp_cull_widen() widened, as the game wrote them.
extern "C" void mp_cull_restore(uint8_t* rdram) {
    if (cull_saved) {
        gpr address = (gpr)(int32_t)cull_address;
        MEM_W(0, address) = cull_words[0];
        MEM_W(4, address) = cull_words[1];
        cull_saved = false;
    }
}
