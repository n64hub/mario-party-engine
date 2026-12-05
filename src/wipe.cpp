// A wipe past 4:3: in a picture wider than 4:3, the black (or the wipe's colour) of every game's screen wipe drawn out
// to the window's left and right edges, where the board or minigame beside 4:3 kept showing through a closing wipe.
//
// Each game's wipe is Hudson's one module (in Mario Party 3 WipeExecAlways and its kin), the decompilations' asm. A
// shape wipe (an iris: a circle, a star, a face) draws the shape as a mask texture in a square centred on the screen,
// then the wipe's colour as up to four fill rectangles around the square: one above and one below it from x 0 to 320,
// one each side of it. A fade, the held colour after a wipe closes, and a shape wipe's first frame are one fill
// rectangle of the whole screen. RT64's Aspect Ratio Expand keeps those rectangles inside 4:3 where the frame's other
// draws reach past it (a board's or a minigame's 3D, widened), so the game's colour never reaches past 4:3 there; a
// rectangle as wide as every scissor of the frame (RT64's framebuffer pair's) it stretches to the window's width
// instead. A game's hooks (its us.toml) call these natives:
// - mp_wipe_fill_start and mp_wipe_fill_end around the function that draws the whole-screen rectangle: that rectangle
//   carried out past the window's edges.
// - mp_wipe_sides where a shape wipe has set its colour for the rectangles around the square: two more of them, from
//   past the window's left edge to 4:3's and from 4:3's right edge to past the window's, so the colour fills the
//   window's sides. The rectangles take the wipe's colour and alpha, so a face's wipe that fades fades its sides with
//   it. mp_wipe_square_sides there, given the square's left and right edges, draws a square wider than 4:3 (below)
//   past it too.
//
// Each aligns its rectangles to the screen's centre (gEXSetRectAlign) and draws them under a scissor of its own as wide
// (gEXSetScissor, pushed and popped around them), WIDE past 4:3 on each side. Not to the window's edges: RT64 places
// what is aligned to the window's left or right edge at its HUD's aspect (the runtime's HUD ratio, 16:9 by default),
// short of a wider window's edges, and a scissor's alignment (gEXSetScissorAlign) can't reach left of 0.
//
// A frame whose picture is 4:3 (a board's opening scene, its map no wider than 4:3, with black at the window's sides:
// patches/board_back.c) keeps its wipes inside 4:3 with it. Its draws keep to the screen's scissor, so RT64 would
// stretch the whole-screen rectangle across the window: mp_wipe_fill_start sets its aspect to the screen's
// (G_EX_ASPECT_ADJUST) instead, which puts it on the 4:3 picture where RT64 puts the game's other rectangles
// (aligned to the screen's centre, its edges would be rounded down to the game's pixels, up to 4 of the window's
// pixels left of the picture), and mp_wipe_sides adds nothing. Mario Party 3's opening scene fades in from white,
// and the window's black sides turned grey with it. It also draws the rectangle under a scissor of the whole screen
// (pushed, and popped by mp_wipe_fill_end): Mario Party 3's opening draws its own copy of the fade (opWipeDraw, the
// Millennium Star's flash of white) under its camera's scissor 8 pixels inside the screen, which a TV's overscan hid,
// and the flash stopped 8 pixels short of the picture's top and bottom.
//
// A shape wipe in a 4:3 picture is all inside 4:3 too. Its rectangles above and below the square run from x 0 to 320,
// as wide as every scissor of such a frame, and so does its square at its largest, clamped to the screen, so RT64
// stretched them across the window and left the rectangles beside the square inside 4:3: Mario Party 1's white star
// wipe on a board's opening scene drew white out to the window's edges above and below the star and the picture's
// black bars beside it. mp_wipe_shape_start and mp_wipe_shape_end, around the shape wipe's draws, set their aspect to
// the screen's (G_EX_ASPECT_ADJUST) in a 4:3 picture.
//
// A square wider than 4:3 in a wider picture (Mario Party 1's circle wipe starts at twice the screen's width, its
// circle past the window's corners) the game clamps to the screen at 0, and as wide as the screen RT64 stretched it
// across the window, a shape too wide for the colour around it, which mp_wipe_sides drew over the circle at the
// window's sides: the board cut to 4:3 for the circle's first frame. mp_wipe_square_sides turns the game's texture
// rectangle into no-ops and draws the whole square instead, aligned to the screen's centre under the wide scissor, its
// texture where the game's would have it, and the colour only past the square. A square whose left edge is the screen's
// (0, the game's square exactly as wide as the screen, halfway through Mario Party 1's star wipe and its Chance Time
// "!") RT64 stretched the same way, so the shape popped larger for that frame: that one is drawn whole too. What is
// drawn stops a pixel past the picture's edges, a rectangle's edges being 10 bits of whole pixels.
//
// A shape wipe sizes its shape for a 4:3 screen: it closes from a square past the screen's corners and opens to one,
// and a wider picture's sides were black (or the wipe's colour) while the shape's points were still in 4:3's corners,
// and snapped off as it opened or on as it closed. mp_wipe_shape_scale, given the shape's size as the wipe module's
// shape function starts (Mario Party 1's func_8007420C(gfx, size, alpha), the size a float in a general register),
// makes it as many times larger as the picture is wider than 4:3 (picture_half), so the shape sweeps the whole width.
// A 4:3 picture's is unchanged.
//
// A shape wipe's square changes size every game frame, and the runtime's RT64 pairs a texture rectangle with the one
// of the frame before that drew the same texture at another scale with the same texels at its corners (its
// RT64_INTERPOLATE_RECT_SCROLLS, for a sprite the game grows or shrinks as it moves) and draws it between the two sizes
// in the frames between the game's. The colour's rectangles around the square, which have no texels to say they are
// the same thing cut, it draws where the game put them. So at a frame rate above the game's the shape was drawn between
// its last size and its new one while the colour stopped at the new square's edges: Mario Party 1's Chance Time "!"
// showed a ring of the scene round its square as it opened, and its "!" larger than the game drew it for a frame.
// mp_wipe_square_sides, which runs after every square the shape wipe draws, gives the shape's tile (tile 0, set before
// the square) palette 0 and 1 in turn, which a texture of intensities doesn't read: no two game frames running draw the
// same tile, and RT64 draws the shape where the game put it, as it does the colour.
//
// Mario Party 3's star grid (its wipe type 2) is no shape in a square: it covers the screen in a grid of stars in two
// passes, each six square rings of 32 pixels round the screen's centre, every ring more opaque than the one inside it,
// so the screen closes from its edges in. The star pass draws each ring as texture rectangles of a star mask, which
// repeats every 32 pixels, the colour pass the same rings as fill rectangles of the wipe's colour, rising later. Its
// last ring is the columns at 4:3's edges, so past them the window showed the scene with no stars over it, only
// mp_wipe_sides' flat colour. mp_wipe_star_stars and mp_wipe_star_colour, where each pass ends, draw the rings on
// past 4:3 as far as the picture reaches, in the alpha the game's numbers give each ring further out, with the
// stars of the mask's texture where the game's grid puts them, so the grid covers the whole window and closes from
// its edges as it does in 4:3.
//
// A 4:3 picture's sides are black whatever its scene draws: mp_wipe_picture_sides, where a game ends the last display
// list of its frame (after its wipe and its text), given the list's next command, fills the window black from past its
// left edge to 4:3's and from 4:3's right edge to past its right edge, two fill rectangles of the window's sides alone
// (RT64 draws a fill rectangle as a clear of its area, which no scissor cuts), and returns the list's next command
// after them. RT64 widens the 3D of a camera whose scissor is the whole screen, and draws a rectangle that samples a
// copy of the frame (a framebuffer's tile) across the window, so a scene the game draws at 4:3 drew past 4:3 over the
// black: Mario Party 2's Crazy Cutters its logs and spiked bars, and Mario Party 3's results on the star stage the
// stage's 3D. A picture drawn no wider than an aspect past 4:3 in a window wider still (picture_short_half) is black
// past its own edges the same way, over what its scene, its wipes and its pictures as wide as the screen draw there,
// which are drawn as a wide picture's are.
//
// A scene that shows something wrong in the screen's outermost lines or columns, which a TV's overscan hid, has them
// black too: recomp_picture_overscan, a native a game's patch calls as each scene starts (Mario Party 3's
// patches/widescreen.c), names how many lines at the top and bottom and columns at the left and right, and
// mp_wipe_picture_sides fills them black with the sides, over its sprites as over its 3D. Mario Party 3's Picking Panic
// leaves the red and yellow stripe between its teams' halves on the screen's last two lines once the halves join for
// its winners, and Awful Tower's rightmost quarter shows another picture in the screen's last two columns.
//
// In a 4:3 window the rectangles cover nothing past the screen. RT64 reads extended commands only after a gEXEnable in
// the same display list, so each start sends one.

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include "display_list.h"

using namespace mp_display_list;

namespace {
    // How far past 4:3 the wipe's colour reaches on each side, in the 320x240 screen's pixels: a window up to 12 times
    // as wide as it is tall.
    constexpr int32_t WIDE = SCREEN_W * 4;
    // A rectangle aligned to the screen's centre is placed from it, half the screen from its left edge.
    constexpr int32_t HALF = SCREEN_W / 2;
    // gbi.h's G_SC_NON_INTERLACE, a scissor's mode.
    constexpr uint32_t NON_INTERLACE = 0;
    // gbi.h's (F3DEX2's) commands and other modes the black at a 4:3 picture's sides is drawn with.
    constexpr uint32_t G_RDPPIPESYNC = 0xE7;
    constexpr uint32_t G_SETOTHERMODE_H = 0xE3;
    constexpr uint32_t G_SETOTHERMODE_L = 0xE2;
    constexpr uint32_t G_SETFILLCOLOR = 0xF7;
    constexpr uint32_t CYCLE_TYPE_SHIFT = 20;
    constexpr uint32_t CYCLE_FILL = 3u << CYCLE_TYPE_SHIFT;
    constexpr uint32_t RENDER_MODE_SHIFT = 3;

    // gDPFillRectangle from (ulx, 0) to (lrx, 240), x in pixels.
    void fill(GfxCommand* command, int32_t ulx, int32_t lrx) {
        command->values.word0 = (0xF6u << 24) | ((uint32_t)(lrx * 4) << 12) | (SCREEN_H * 4);
        command->values.word1 = ((uint32_t)(ulx * 4) << 12);
    }

    // gEXPushScissor, then a scissor from WIDE left of 4:3 to WIDE right of it. Three commands.
    void push_wide_scissor(GfxCommand* commands) {
        gEXPushScissor(&commands[0]);
        gEXSetScissor(&commands[1], NON_INTERLACE, G_EX_ORIGIN_CENTER, G_EX_ORIGIN_CENTER, -WIDE - HALF, 0, WIDE + HALF,
                      SCREEN_H);
    }

    // gEXSetRectAlign of RT64's own. Two commands.
    void rect_own(GfxCommand* commands) {
        gEXSetRectAlign(commands, G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, 0, 0, 0, 0);
    }

    // The scene's lines and columns a TV's overscan hid that are drawn black (recomp_picture_overscan): top, bottom,
    // left, right.
    int32_t overscan[4] = { 0, 0, 0, 0 };

    // gDPFillRectangle across the screen from line top to line bottom.
    void fill_lines(GfxCommand* command, int32_t top, int32_t bottom) {
        command->values.word0 = (0xF6u << 24) | ((uint32_t)(SCREEN_W * 4) << 12) | (uint32_t)(bottom * 4);
        command->values.word1 = (uint32_t)(top * 4);
    }

    // Whether mp_wipe_fill_start pushed the wide scissor (a picture wider than 4:3), for mp_wipe_fill_end.
    bool fill_wide = false;
    // Whether mp_wipe_shape_start set the screen's aspect, for mp_wipe_shape_end.
    bool shape_adjusted = false;

    // gbi.h's commands a shape wipe draws its square with, and how far back from the colour's rectangles they are
    // looked for.
    constexpr uint32_t G_NOOP = 0x00;
    constexpr uint32_t G_TEXRECT = 0xE4;
    constexpr uint32_t G_RDPHALF_1 = 0xE1;
    constexpr uint32_t G_RDPHALF_2 = 0xF1;
    constexpr uint32_t G_SETCOMBINE = 0xFC;
    constexpr uint32_t G_SETTILE = 0xF5;
    // gbi.h's G_IM_FMT_CI, the one format whose tile's palette is read.
    constexpr uint32_t FMT_CI = 2;
    constexpr int LOOK_BACK = 32;

    // The palette the shape's tile takes next (unpair_shape).
    uint32_t shape_palette = 0;

    // The shape's tile (tile 0), found back from *gfx before its square, given palette 0 or 1, the other of the last
    // square's, unless its texture is of colour indices.
    void unpair_shape(uint8_t* rdram, gpr gfx) {
        gpr at = (int32_t)MEM_W(0, gfx);
        for (int i = 1; i <= LOOK_BACK; i++) {
            gpr command = at - 8 * i;
            uint32_t word0 = (uint32_t)MEM_W(0, command);
            uint32_t word1 = (uint32_t)MEM_W(4, command);
            if (((word0 >> 24) != G_SETTILE) || (((word1 >> 24) & 7) != 0)) {
                continue;
            }
            if (((word0 >> 21) & 7) != FMT_CI) {
                MEM_W(4, command) = (int32_t)((word1 & ~(0xFu << 20)) | (shape_palette << 20));
                shape_palette ^= 1;
            }
            return;
        }
    }

    // How far the frame's picture reaches each side of the screen's middle, in the screen's pixels.
    float picture_half() {
        if (picture_is_4x3()) {
            return HALF;
        }
        float half = picture_short_half();
        return (half > 0.0f) ? half : SCREEN_H * picture_aspect() / 2.0f;
    }

    // The whole square from left (0 or less) to right in place of the game's texture rectangle, which is the square
    // clamped to the screen from x 0 and y 0, found back from *gfx with the combine it was drawn with (the one before
    // the colour's) and made no-ops. The texture is at s at x 0 (S10.5, a step of x dsdx of S5.10's 1024 a texel), so
    // at x it is x * dsdx / 32 on from it. What is drawn stops a pixel past the picture's edges: a rectangle's edges
    // are 10 bits of whole pixels, and the square of a wipe sized for a picture wider than 2:1 is wider than that.
    // Its bottom is the screen's, which a square as wide as the screen is past. Seven commands, or none if they aren't
    // there.
    int whole_square(uint8_t* rdram, gpr gfx, int32_t left, int32_t right, GfxCommand* commands) {
        gpr at = (int32_t)MEM_W(0, gfx);
        gpr rect = 0;
        gpr combine = 0;
        gpr colour_combine = 0;
        for (int i = 1; (i <= LOOK_BACK) && (combine == 0); i++) {
            gpr command = at - 8 * i;
            uint32_t op = (uint32_t)MEM_W(0, command) >> 24;
            if ((op == G_SETCOMBINE) && (colour_combine == 0)) {
                colour_combine = command;
            }
            else if ((op == G_SETCOMBINE) && (rect != 0)) {
                combine = command;
            }
            else if ((op == G_TEXRECT) && (colour_combine != 0) && (rect == 0)) {
                rect = command;
            }
        }
        if ((combine == 0) || (((uint32_t)MEM_W(8, rect) >> 24) != G_RDPHALF_1) ||
            (((uint32_t)MEM_W(16, rect) >> 24) != G_RDPHALF_2)) {
            return 0;
        }

        int32_t reach = (int32_t)std::ceil(picture_half()) + 1;
        left = std::max(left, HALF - reach);
        right = std::min(right, HALF + reach);
        uint32_t rect1 = (uint32_t)MEM_W(4, rect);
        uint32_t coords = (uint32_t)MEM_W(12, rect);
        uint32_t steps = (uint32_t)MEM_W(20, rect);
        int32_t s = (int16_t)(coords >> 16) + left * (int16_t)(steps >> 16) / 32;
        int32_t t = (int16_t)(coords & 0xFFFF);
        for (int i = 0; i < 3; i++) {
            MEM_W(8 * i, rect) = (int32_t)(G_NOOP << 24);
            MEM_W(8 * i + 4, rect) = 0;
        }

        commands[0].values.word0 = (uint32_t)MEM_W(0, combine);
        commands[0].values.word1 = (uint32_t)MEM_W(4, combine);
        // From 0 to its width, placed from the screen's centre at left.
        gEXSetRectAlign(&commands[1], G_EX_ORIGIN_CENTER, G_EX_ORIGIN_CENTER, (left - HALF) * 4, 0, (left - HALF) * 4,
                        0);
        commands[3].values.word0 = (G_TEXRECT << 24) | ((uint32_t)((right - left) * 4) << 12) | (SCREEN_H * 4);
        commands[3].values.word1 = rect1 & 0x07000FFF;
        commands[4].values.word0 = G_RDPHALF_1 << 24;
        commands[4].values.word1 = ((uint32_t)(s & 0xFFFF) << 16) | (uint32_t)(t & 0xFFFF);
        commands[5].values.word0 = G_RDPHALF_2 << 24;
        commands[5].values.word1 = steps;
        // Back to the colour's.
        commands[6].values.word0 = (uint32_t)MEM_W(0, colour_combine);
        commands[6].values.word1 = (uint32_t)MEM_W(4, colour_combine);
        return 7;
    }

    // The colour from WIDE left of 4:3 to the square's left edge and from its right edge to WIDE right of 4:3, and a
    // square that reaches past 4:3 drawn whole.
    void sides(uint8_t* rdram, gpr gfx, int32_t left, int32_t right) {
        if (picture_is_4x3()) {
            return;
        }

        GfxCommand commands[20];
        gEXEnable(&commands[0]);
        push_wide_scissor(&commands[1]);
        int count = 4;
        int past = (left <= 0) ? whole_square(rdram, gfx, left, right, &commands[count]) : 0;
        count += past;
        if (past == 0) {
            // From WIDE left of 4:3's left edge to it.
            gEXSetRectAlign(&commands[count], G_EX_ORIGIN_CENTER, G_EX_ORIGIN_NONE, (-WIDE - HALF) * 4, 0, 0, 0);
            fill(&commands[count + 2], 0, 0);
            // From 4:3's right edge to WIDE right of it.
            gEXSetRectAlign(&commands[count + 3], G_EX_ORIGIN_NONE, G_EX_ORIGIN_CENTER, 0, 0, (WIDE - HALF) * 4, 0);
            fill(&commands[count + 5], SCREEN_W, SCREEN_W);
        }
        else {
            // The same from the square's edges, placed from the screen's centre as the square is.
            gEXSetRectAlign(&commands[count], G_EX_ORIGIN_CENTER, G_EX_ORIGIN_CENTER, (-WIDE - HALF) * 4, 0,
                            (left - HALF) * 4, 0);
            fill(&commands[count + 2], 0, 0);
            gEXSetRectAlign(&commands[count + 3], G_EX_ORIGIN_CENTER, G_EX_ORIGIN_CENTER,
                            (right - SCREEN_W - HALF) * 4, 0, (WIDE - HALF) * 4, 0);
            fill(&commands[count + 5], SCREEN_W, SCREEN_W);
        }
        count += 6;
        rect_own(&commands[count]);
        gEXPopScissor(&commands[count + 2]);
        emit(rdram, gfx, commands, count + 3);
    }

    // gbi.h's gDPSetPrimColor, whose alpha a ring of the star grid's wipe is drawn with.
    constexpr uint32_t G_SETPRIMCOLOR = 0xFA;
    // The star grid's rings: ring k is the square from 4:3's (144 - 32k, 104 - 32k) to (176 + 32k, 136 + 32k) less
    // ring k - 1's, so from ring 4 out it is two columns of the screen's whole height, the left one from 144 - 32k to
    // 176 - 32k. The game draws six; the sixth, ring 5, is the columns at 4:3's edges, of which it draws the 16 pixels
    // inside the screen.
    constexpr int32_t RING = 32;
    constexpr int32_t RING_LEFT = 144;
    constexpr int32_t RING_TOP = 104;
    constexpr int GAME_RINGS = 6;
    // The wipe's progress (0 to 1) as its star pass ended, for its colour pass.
    float star_progress = 0.0f;

    // The alpha of ring k of a pass whose alpha is progress * scale * 255 - less for ring 0 and step more for each ring
    // out, at most 255, as the game counts it in floats; -1 for a ring the game doesn't draw, which it skips while the
    // ring after it would still be clear.
    int32_t ring_alpha(float progress, float scale, float less, float step, int k) {
        float alpha = progress * scale;
        alpha = alpha * 255.0f;
        alpha = alpha - less;
        alpha = std::min(alpha, 255.0f);
        for (int i = 0; i < k; i++) {
            alpha = std::min(alpha + step, 255.0f);
        }
        if (std::min(alpha + step, 255.0f) <= 0.0f) {
            return -1;
        }
        return (int32_t)std::max(alpha, 0.0f);
    }

    // The star grid's rings past 4:3: ring 5's columns where they leave the screen, then rings 6, 7 and on, as far as
    // the picture reaches, each a column each side of the screen's whole height in its own alpha (ring_alpha with the
    // pass's numbers), its star mask's texture rectangle in the star pass (stars), a fill rectangle of the wipe's
    // colour in the colour pass. The rest of the pass's state (the mask's tile, the combine, the colour) is the game's,
    // as its last ring left it.
    void star_rings(uint8_t* rdram, gpr gfx, bool stars, float progress, float scale, float less, float step) {
        if (picture_is_4x3()) {
            return;
        }
        // The colour of the game's last ring, its prim colour, found back from *gfx.
        gpr at = (int32_t)MEM_W(0, gfx);
        uint32_t prim1 = 0;
        bool found = false;
        for (int i = 1; (i <= LOOK_BACK) && !found; i++) {
            gpr command = at - 8 * i;
            if (((uint32_t)MEM_W(0, command) >> 24) == G_SETPRIMCOLOR) {
                prim1 = (uint32_t)MEM_W(4, command);
                found = true;
            }
        }
        if (!found) {
            return;
        }

        int32_t reach = (int32_t)std::ceil(picture_half()) + 1;
        int32_t far_left = HALF - reach;
        int32_t far_right = HALF + reach;
        std::vector<GfxCommand> commands(4);
        gEXEnable(&commands[0]);
        push_wide_scissor(&commands[1]);
        for (int k = GAME_RINGS - 1; RING_LEFT + RING - RING * k > far_left; k++) {
            int32_t alpha = ring_alpha(progress, scale, less, step, k);
            if (alpha < 0) {
                continue;
            }
            GfxCommand colour;
            colour.values.word0 = G_SETPRIMCOLOR << 24;
            colour.values.word1 = (prim1 & 0xFFFFFF00u) | (uint32_t)alpha;
            commands.push_back(colour);
            // The ring's left column, from far_left at most to 4:3's left edge at most, and its right one the same
            // way round.
            int32_t ring_left = RING_LEFT - RING * k;
            int32_t ring_right = RING_LEFT + RING * k;
            const int32_t columns[2][3] = {
                { std::max(ring_left, far_left), std::min(ring_left + RING, 0), ring_left },
                { std::max(ring_right, SCREEN_W), std::min(ring_right + RING, far_right), ring_right },
            };
            for (const auto& column : columns) {
                int32_t left = column[0];
                int32_t width = column[1] - left;
                if (width <= 0) {
                    continue;
                }
                size_t n = commands.size();
                commands.resize(n + (stars ? 5 : 3));
                // From 0 to its width, moved to left: with no origin, as the game's own rings are placed, so the
                // column meets them on the same pixel. An edge with an origin is snapped to the picture's grid of
                // whole pixels, a pixel short of where the game's edge is at some window sizes (1280x720 put a
                // line of the scene between ring 5's two halves and doubled its colour on the right).
                gEXSetRectAlign(&commands[n], G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, left * 4, 0, left * 4, 0);
                if (!stars) {
                    fill(&commands[n + 2], 0, width);
                    continue;
                }
                // The mask's texture as the game places it: its texel 0 at the ring's top left (its column's top
                // RING_TOP - RING * k), so the stars go on in the game's grid. Kept within S10.5 (a texture's
                // repeat is a power of two of 256 texels at most).
                int32_t s = (left - column[2]) & 0xFF;
                int32_t t = (RING * k - RING_TOP) & 0xFF;
                commands[n + 2].values.word0 = (G_TEXRECT << 24) | ((uint32_t)(width * 4) << 12) | (SCREEN_H * 4);
                commands[n + 2].values.word1 = 0;
                commands[n + 3].values.word0 = G_RDPHALF_1 << 24;
                commands[n + 3].values.word1 = ((uint32_t)(s * 32) << 16) | (uint32_t)(t * 32);
                commands[n + 4].values.word0 = G_RDPHALF_2 << 24;
                commands[n + 4].values.word1 = 0x04000400;
            }
        }
        size_t n = commands.size();
        commands.resize(n + 4);
        rect_own(&commands[n]);
        gEXPopScissor(&commands[n + 2]);
        // The game's last colour back.
        commands[n + 3].values.word0 = G_SETPRIMCOLOR << 24;
        commands[n + 3].values.word1 = prim1;
        emit(rdram, gfx, commands.data(), (int)commands.size());
    }
}

extern "C" void mp_wipe_fill_start(uint8_t* rdram, gpr gfx) {
    fill_wide = !picture_is_4x3();
    if (!fill_wide) {
        GfxCommand commands[4];
        gEXEnable(&commands[0]);
        gEXSetRectAspect(&commands[1], G_EX_ASPECT_ADJUST);
        gEXPushScissor(&commands[2]);
        whole_screen(&commands[3]);
        emit(rdram, gfx, commands, 4);
        return;
    }

    GfxCommand commands[6];
    gEXEnable(&commands[0]);
    push_wide_scissor(&commands[1]);
    // The game's rectangle from 0 to 320: its left edge WIDE left of 4:3's, its right edge WIDE right of it.
    gEXSetRectAlign(&commands[4], G_EX_ORIGIN_CENTER, G_EX_ORIGIN_CENTER, (-WIDE - HALF) * 4, 0, (WIDE - HALF) * 4, 0);
    emit(rdram, gfx, commands, 6);
}

extern "C" void mp_wipe_fill_end(uint8_t* rdram, gpr gfx) {
    if (!fill_wide) {
        GfxCommand commands[2];
        gEXSetRectAspect(&commands[0], G_EX_ASPECT_AUTO);
        gEXPopScissor(&commands[1]);
        emit(rdram, gfx, commands, 2);
        return;
    }
    fill_wide = false;

    GfxCommand commands[3];
    rect_own(&commands[0]);
    gEXPopScissor(&commands[2]);
    emit(rdram, gfx, commands, 3);
}

extern "C" void mp_wipe_shape_start(uint8_t* rdram, gpr gfx) {
    shape_adjusted = picture_is_4x3();
    if (!shape_adjusted) {
        return;
    }

    GfxCommand commands[2];
    gEXEnable(&commands[0]);
    gEXSetRectAspect(&commands[1], G_EX_ASPECT_ADJUST);
    emit(rdram, gfx, commands, 2);
}

extern "C" void mp_wipe_shape_end(uint8_t* rdram, gpr gfx) {
    if (!shape_adjusted) {
        return;
    }
    shape_adjusted = false;

    GfxCommand command;
    gEXSetRectAspect(&command, G_EX_ASPECT_AUTO);
    emit(rdram, gfx, &command, 1);
}

extern "C" void mp_wipe_sides(uint8_t* rdram, gpr gfx) {
    sides(rdram, gfx, 0, SCREEN_W);
}

extern "C" void mp_wipe_square_sides(uint8_t* rdram, gpr gfx, gpr left, gpr right) {
    unpair_shape(rdram, gfx);
    sides(rdram, gfx, (int16_t)left, (int16_t)right);
}

// Mario Party 3's star grid (its wipe type 2, func_800641C8_main(gfx, progress)): mp_wipe_star_stars where its star
// pass ends, given the progress (a float in a general register), and mp_wipe_star_colour where its colour pass ends.
// The star pass's ring k is drawn in progress * 1.2 * 255 - 51 + 8k, the colour pass's in progress * 1.4 * 255 - 102
// + 16k.
extern "C" void mp_wipe_star_stars(uint8_t* rdram, gpr gfx, gpr progress) {
    uint32_t bits = (uint32_t)progress;
    std::memcpy(&star_progress, &bits, sizeof(star_progress));
    star_rings(rdram, gfx, true, star_progress, 1.2f, 51.0f, 8.0f);
}

extern "C" void mp_wipe_star_colour(uint8_t* rdram, gpr gfx) {
    star_rings(rdram, gfx, false, star_progress, 1.4f, 102.0f, 16.0f);
}

extern "C" gpr mp_wipe_shape_scale(uint8_t* rdram, gpr scale) {
    // The shape's size, a float in a general register (the function's second argument), as many times larger as the
    // picture is wider than 4:3.
    uint32_t bits = (uint32_t)scale;
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    value *= picture_half() / HALF;
    std::memcpy(&bits, &value, sizeof(bits));
    return (gpr)(int32_t)bits;
}

// DIAG (to be dropped): one frame's display list, MP_DL_LOG seconds after the first frame.
#include <chrono>
#include <cstdio>
#include <cstdlib>
static int diag_tris = 0;
static gpr diag_branch = 0;
static void diag_walk(uint8_t* rdram, gpr at, gpr end, int depth) {
    for (int n = 0; (n < 20000) && (at != end); n++, at += 8) {
        uint32_t w0 = (uint32_t)MEM_W(0, at);
        uint32_t w1 = (uint32_t)MEM_W(4, at);
        uint32_t op = w0 >> 24;
        if (op == 0xDF) {
            fprintf(stderr, "DIAG dl %d %08X: DF (tris %d)\n", depth, (uint32_t)at, diag_tris);
            diag_tris = 0;
            if (depth > 0) {
                return;
            }
            continue;
        }
        if (((w0 == 0xE0525464u) || (w0 == 0x00525464u)) && (((w1 >> 28) == 3) || ((w1 >> 28) == 4))) {
            fprintf(stderr, "DIAG dl %d %08X: %08X %08X  ex %s (tris %d)\n", depth, (uint32_t)at, w0, w1,
                    ((w1 >> 28) == 3) ? "call" : "branch", diag_tris);
            diag_tris = 0;
            if (depth < 6) {
                diag_walk(rdram, (gpr)(int32_t)((w1 & 0x0FFFFFFFu) | 0x80000000u), 0, depth + 1);
            }
            if ((w1 >> 28) == 4) {
                return;
            }
            continue;
        }
        if ((op == 0x05) || (op == 0x06) || (op == 0x07)) {
            diag_tris++;
        }
        bool show = (op == 0xDA) || (op == 0xED) || (op == 0xE4) || (op == 0xE5) || (op == 0xF6) || (op == 0xF7) || (op == 0xDC) ||
                    (op == 0x64) || (op == 0xDE) || (op == 0xFF) || (op == 0xF8) || (op == 0xFE);
        static int diag_raw = 0;
        if (!show && (diag_raw < 8000) && (op != 0x05) && (op != 0x06) && (op != 0x07)) {
            diag_raw++;
            fprintf(stderr, "DIAG raw %d %08X: %08X %08X\n", depth, (uint32_t)at, w0, w1);
        }
        if (show) {
            fprintf(stderr, "DIAG dl %d %08X: %08X %08X (tris %d)", depth, (uint32_t)at, w0, w1, diag_tris);
            diag_tris = 0;
            if ((op == 0xE4) || (op == 0xF6) || (op == 0xED)) {
                fprintf(stderr, "  (%.2f,%.2f)-(%.2f,%.2f)", ((op == 0xED) ? ((w0 >> 12) & 0xFFF) : ((w1 >> 12) & 0xFFF)) / 4.0,
                        ((op == 0xED) ? (w0 & 0xFFF) : (w1 & 0xFFF)) / 4.0,
                        ((op == 0xED) ? ((w1 >> 12) & 0xFFF) : ((w0 >> 12) & 0xFFF)) / 4.0,
                        ((op == 0xED) ? (w1 & 0xFFF) : (w0 & 0xFFF)) / 4.0);
            }
            if (op == 0xDC) {
                gpr v = (gpr)(int32_t)w1;
                if ((w1 >> 24) == 0x80) {
                    fprintf(stderr, "  vp %d %d %d %d", (int16_t)MEM_H(0, v), (int16_t)MEM_H(2, v), (int16_t)MEM_H(8, v),
                            (int16_t)MEM_H(10, v));
                }
            }
            fprintf(stderr, "\n");
        }
        if ((op == 0xE4) || (op == 0xE5)) {
            at += 8;  // its texture words (F3DEX2: E1 and F1 follow)
            at += 8;
        }
        if ((op == 0xDE) && (depth == 0) && ((w0 >> 16) & 1)) { diag_branch = (gpr)(int32_t)w1; }
        if ((op == 0xDE) && ((w1 >> 24) == 0x80) && (depth < 4)) {
            diag_walk(rdram, (gpr)(int32_t)w1, 0, depth + 1);
            if ((w0 >> 16) & 1) {
                return;
            }
        }
    }
}
static void diag_frame(uint8_t* rdram, gpr at) {
    static const char* env = getenv("MP_DL_LOG");
    static auto t0 = std::chrono::steady_clock::now();
    static bool done = false;
    if ((env == nullptr) || done) {
        return;
    }
    if (std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() < atof(env)) {
        return;
    }
    done = true;
    gpr start = 0;
    int count = MEM_BU(0, (gpr)(int32_t)0x800FDBCA);
    for (int i = 0; i < count && i < 8; i++) {
        gpr s = (gpr)(int32_t)MEM_W(i * 4, (gpr)(int32_t)0x800FD810);
        if ((s <= at) && (s > start)) {
            start = s;
        }
    }
    fprintf(stderr, "DIAG frame list %08X to %08X\n", (uint32_t)start, (uint32_t)at);
    if (start != 0) {
        diag_walk(rdram, start, at, 0);
        for (gpr p = start + 0xFB0; (diag_branch != 0) && (p < diag_branch); p += 8) {
            fprintf(stderr, "DIAG pre %08X: %08X %08X\n", (uint32_t)p, (uint32_t)MEM_W(0, p), (uint32_t)MEM_W(4, p));
        }
        for (gpr p = diag_branch; (p != 0) && (p < at); p += 8) {
            uint32_t w0 = (uint32_t)MEM_W(0, p);
            uint32_t w1 = (uint32_t)MEM_W(4, p);
            uint32_t o = w0 >> 24;
            if ((p >= at - 0x500) || ((o != 0xE4) && (o != 0xE1) && (o != 0xF1) && (o != 0x05) && (o != 0x06) && (o != 0x07))) {
                fprintf(stderr, "DIAG lin %08X: %08X %08X\n", (uint32_t)p, w0, w1);
            }
        }
    }
}

extern "C" gpr mp_wipe_picture_sides(uint8_t* rdram, gpr at) {
    diag_frame(rdram, at);
    // How far the picture reaches each side of the screen's middle, in the screen's pixels and in quarter pixels.
    float half = picture_is_4x3() ? HALF : picture_short_half();
    if (half <= 0.0f) {
        return at;
    }
    int32_t half4 = (int32_t)std::lround(half * 4.0f);

    GfxCommand commands[28];
    gEXEnable(&commands[0]);
    commands[1].values.word0 = G_RDPPIPESYNC << 24;
    commands[1].values.word1 = 0;
    gEXPushOtherMode(&commands[2]);
    gEXPushFillColor(&commands[3]);
    push_wide_scissor(&commands[4]);
    // Fill mode (gDPSetCycleType), no blending (gDPSetRenderMode), and black of a 16-bit frame (gDPSetFillColor).
    commands[7].values.word0 = (G_SETOTHERMODE_H << 24) | ((32 - CYCLE_TYPE_SHIFT - 2) << 8) | (2 - 1);
    commands[7].values.word1 = CYCLE_FILL;
    commands[8].values.word0 = (G_SETOTHERMODE_L << 24) | ((32 - RENDER_MODE_SHIFT - 29) << 8) | (29 - 1);
    commands[8].values.word1 = 0;
    commands[9].values.word0 = G_SETFILLCOLOR << 24;
    commands[9].values.word1 = 0x00010001;
    // From WIDE left of 4:3's left edge to the picture's: a fill rectangle reaches 3/4 of a pixel past its right edge
    // (RT64 draws it as a clear of its own area, under no scissor), taken off here. RT64 rounds an aligned rectangle's
    // edges down to the game's pixels in the window, which put this one's right edge a pixel short of the picture's: it
    // ends a pixel on. The columns the scene's overscan hid inside the picture's left edge go with it.
    gEXSetRectAlign(&commands[10], G_EX_ORIGIN_CENTER, G_EX_ORIGIN_CENTER, (-WIDE - HALF) * 4, 0,
                    4 - half4 - 3 + overscan[2] * 4, 0);
    fill(&commands[12], 0, 0);
    // From the picture's right edge to WIDE right of 4:3's, its left edge a pixel on for the same reason, which put it
    // a pixel inside the picture, and the columns the overscan hid inside it.
    gEXSetRectAlign(&commands[13], G_EX_ORIGIN_CENTER, G_EX_ORIGIN_CENTER, half4 + (1 - SCREEN_W) * 4 - overscan[3] * 4,
                    0, (WIDE - HALF) * 4, 0);
    fill(&commands[15], SCREEN_W, SCREEN_W);
    int count = 16;
    // The lines the overscan hid at the top and the bottom, from WIDE left of 4:3 to WIDE right of it. A fill
    // rectangle takes in the line at its bottom edge too (a whole line more, in plays at 1280x720 and 1920x1080), so
    // the top's ends a line short of the last line it covers; the bottom's goes past the screen.
    if (overscan[0] > 0) {
        gEXSetRectAlign(&commands[count], G_EX_ORIGIN_CENTER, G_EX_ORIGIN_CENTER, (-WIDE - HALF) * 4, 0,
                        (WIDE - HALF) * 4, 0);
        fill_lines(&commands[count + 2], 0, overscan[0] - 1);
        count += 3;
    }
    if (overscan[1] > 0) {
        gEXSetRectAlign(&commands[count], G_EX_ORIGIN_CENTER, G_EX_ORIGIN_CENTER, (-WIDE - HALF) * 4, 0,
                        (WIDE - HALF) * 4, 0);
        fill_lines(&commands[count + 2], SCREEN_H - overscan[1], SCREEN_H);
        count += 3;
    }
    rect_own(&commands[count]);
    commands[count + 2].values.word0 = G_RDPPIPESYNC << 24;
    commands[count + 2].values.word1 = 0;
    gEXPopScissor(&commands[count + 3]);
    gEXPopFillColor(&commands[count + 4]);
    gEXPopOtherMode(&commands[count + 5]);
    count += 6;
    for (int i = 0; i < count; i++) {
        MEM_W(0, at) = commands[i].values.word0;
        MEM_W(4, at) = commands[i].values.word1;
        at += 8;
    }
    return at;
}

// recomp_picture_overscan(top, bottom, left, right), a native a game's patch calls as each scene starts: the screen's
// lines at its top and bottom and columns at its left and right that a TV's overscan hid, drawn black with a 4:3
// picture's sides (mp_wipe_picture_sides), 0 for none, at most 16 (the console's overscan border's width).
extern "C" void recomp_picture_overscan(uint8_t* rdram, recomp_context* ctx) {
    const gpr args[4] = { ctx->r4, ctx->r5, ctx->r6, ctx->r7 };
    for (int i = 0; i < 4; i++) {
        overscan[i] = std::clamp((int32_t)args[i], 0, 16);
    }
}
