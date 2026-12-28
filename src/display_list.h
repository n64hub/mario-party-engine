// Writing commands into a game's display list from a native its us.toml hooks call: the game's code is the
// decompilations' asm, so a native gets the address of the list's next-command pointer (a Gfx**) and writes there.
//
// RT64 reads extended commands only after a gEXEnable in the same display list, so a native that writes them sends one.

#pragma once

#include <cstdint>

#include "recomp.h"

#define F3DEX_GBI_2
#include "rt64_extended_gbi.h"

namespace mp_display_list {
    constexpr int32_t SCREEN_W = 320;
    constexpr int32_t SCREEN_H = 240;
    // gDPSetScissor.
    constexpr uint32_t G_SETSCISSOR = 0xED;

    // Whether the frame's picture is 4:3, as the engine's patches/board_back.c last told src/hud.cpp.
    bool picture_is_4x3();
    // How far the frame's picture reaches each side of the screen's middle, in the 320x240 screen's pixels, when it
    // stops short of the window's edges: a scene drawn no wider than an aspect past 4:3 (patches/board_back.c's
    // board_back_scene_widest) in a window wider still. 0 for a picture that reaches them, or a 4:3 one.
    float picture_short_half();
    // The aspect ratio the picture is drawn at, the window's with Aspect Ratio Expand (src/aspect_ratio.cpp).
    float picture_aspect();
    // How far toward the window's sides RT64 draws what is placed from an origin (G_EX_ORIGIN_*) under the HUD
    // placement, from 0, all at the window's centre, to 1, at its sides (src/aspect_ratio.cpp).
    float hud_share();
    // The aspect ratio the game plays by: in an online match the one every copy agreed (mp_play_aspect_ratio, the
    // widest window in the room), out of one picture_aspect. For what stays in the game's memory, which each player's
    // window shape must not change (src/aspect_ratio.cpp's header).
    float play_aspect();
    // Where play_aspect reads the match's from (0 out of one): src/netplay/engine_native.cpp's register_game.
    void set_play_aspect_source(float (*source)());

    // Writes commands at *gfx, the display list's next command, and moves it past them.
    inline void emit(uint8_t* rdram, gpr gfx, const GfxCommand* commands, int count) {
        gpr at = (int32_t)MEM_W(0, gfx);
        for (int i = 0; i < count; i++) {
            MEM_W(0, at) = commands[i].values.word0;
            MEM_W(4, at) = commands[i].values.word1;
            at += 8;
        }
        MEM_W(0, gfx) = (int32_t)at;
    }

    // gDPSetScissor of the whole screen.
    inline void whole_screen(GfxCommand* command) {
        command->values.word0 = (G_SETSCISSOR << 24);
        command->values.word1 = ((SCREEN_W * 4) << 12) | (SCREEN_H * 4);
    }

    // gEXSetScissorAlign: every scissor until the next one aligned to the window's edges, so that one of the whole
    // screen is the whole window. Three commands.
    inline void scissor_to_window(GfxCommand* commands) {
        gEXSetScissorAlign(commands, G_EX_ORIGIN_LEFT, G_EX_ORIGIN_RIGHT, 0, 0, -SCREEN_W, 0, 0, 0, SCREEN_W, SCREEN_H);
    }

    // gEXSetScissor of the whole window however wide, placed from the screen's centre: from 4 screens left of 4:3's
    // left edge to 4 right of its right edge. One aligned to the window's edges (scissor_to_window) stops short of them
    // in a window wider than the HUD's aspect: RT64 places LEFT and RIGHT at the HUD's (16:9 by default, RecompFrontend's
    // HUD Ratio), and gEXSetScissorAlign's bounds go no further left than x 0. Two commands.
    inline void scissor_whole_window(GfxCommand* commands) {
        constexpr int32_t WIDE = SCREEN_W * 4;
        constexpr int32_t HALF = SCREEN_W / 2;
        constexpr uint32_t NON_INTERLACE = 0; // gbi.h's G_SC_NON_INTERLACE
        gEXSetScissor(commands, NON_INTERLACE, G_EX_ORIGIN_CENTER, G_EX_ORIGIN_CENTER, -WIDE - HALF, 0, WIDE + HALF,
                      SCREEN_H);
    }

    // gEXSetScissorAlign back to RT64's own, which has no bounds; these are the furthest the command holds. Three
    // commands.
    inline void scissor_own(GfxCommand* commands) {
        gEXSetScissorAlign(commands, G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, 0, 0, 0, 0, 0, 0, 0x3FFF, 0x3FFF);
    }
}
