#include "patches.h"
#include "rt64_extended_gbi.h"
#include "board_back.h"
#include "camera_view.h"

// A board's background past 4:3, panning with the board's 3D at the display's rate. Each game draws a board's
// background as a map of 64x48 tiles it streams in from the ROM as the camera moves, the tiles under the camera's
// 320x240 as rectangles, before the board's 3D. RT64's Aspect Ratio Expand widens the 3D but can't draw tiles the game
// never drew, and keeps a 4:3 picture's rectangles inside 4:3, so a board drew in a 4:3 box with its 3D spaces and
// characters out past it on black. A game's patch picks the tiles under a wider picture (its own code: each game streams
// them its own way) and draws them through these:
//
// - board_back_begin: a list of the tiles' own, one of a ring of them a frame that the frame's list branches to, as the
//   tiles take several times the commands the game's rectangles do, and a frame's display list buffer has the size the
//   game gives it for what it draws. A scissor to the window's edges, and black behind the tiles for past the map's own
//   edges: the game never clears a board's frame (its tiles cover 4:3), so the window's sides would show what an
//   earlier frame left there.
// - board_back_begin_blended: the same list for tiles the game draws see-through (an alpha under 255), with black only
//   past the map's sides (board_back_view), not behind the tiles. The game never clears the frame, so on a console
//   such tiles blend over the picture the frame before left in the framebuffer: the same tiles where the view holds
//   still, which a few frames bring to the tiles' full brightness, and what moves over them (Mario Party 1's ending
//   fireworks) fading out behind it. Over black they were only as bright as their alpha: Mario Party 1's board ending
//   (its alpha 0x60 and 0xC0 shot by shot) drew its backdrop at 38% and 75% of its brightness, and its opaque picture
//   of the stage in the middle (the game's own rectangles, at full brightness) showed as stair-stepped light blocks
//   cut out of a dark screen. RT64 keeps a framebuffer's picture from one frame to the next, so blended over it the
//   tiles come to their full brightness as they do on a console.
// - board_back_end: while a wipe closes the camera's scissor (camera_view_wipe: Mario Party 1's and 2's to a band
//   between turns, 3's sideways), black past it over the tiles, as on a console, where the game draws them after
//   setting it: under the window's scissor alone, the board's map stayed in view and only its 3D spaces were wiped
//   away. The tiles stay under the window's scissor, as RT64 keeps a view whose scissors don't span the frame's width
//   inside 4:3, so under the wipe's own the map was cut off at 4:3's side. The black is quads in the tiles' own picture,
//   from where the camera's scissor's edges fall in it out past the window's edges: RT64's rectangles, a fill's or one
//   through the combiner, stopped a strip short of the window's edges, which showed the map. With the camera's
//   projection and viewport put back, which RT64 counts as a new projection, a sideways wipe's triangle of no area
//   again (camera_view_span), so the 3D the game draws after the map keeps the window's viewport under the wipe.
// - board_back_area: the part of the map the game's patch picks the tiles of, under the picture at this frame's view and
//   every view RT64 draws between the last frame's and it. board_back_side: how far past 4:3 that picture goes. Every
//   window took a 21:9 picture's tiles, so a 32:9 one was black past them, a tenth of its width at a side.
// - board_back_view: the 320x240 picture's projection, kept to its aspect (G_EX_ASPECT_ADJUST, so that the window's
//   sides show more of the map, not a stretched 4:3), and the scroll and zoom as a matrix. RT64 draws frames between the
//   game's at the display's rate by interpolating matrices, and never moves a rectangle, so drawn as rectangles the
//   board stood still between its frames while the 3D spaces on it moved, and slid under them in a pan: the scroll's
//   matrix is interpolated as the 3D camera is, unless the view jumped (a cut, not a pan). Its zoom and its move are
//   interpolated apart (G_EX_INTERPOLATE_DECOMPOSE): a simple group with its rotation skipped takes the new frame's
//   3x3, the zoom, and lerps only the last row, the move, which is the zoom times the scroll, so a frame halfway through
//   a zoom drew at the new zoom from a place off the view by half the zoom's change times the scroll, tens of the map's
//   pixels across a big map, and showed the black past the tiles picked at a window's edge.
// - board_back_tile: a 64x48 tile at its place on the map, with the texels past its right and bottom edges that its
//   neighbours on the map hold, so that a filtered tile meets them without a seam (below).
// - board_back_tile_around: the same from a 32-bit picture of the tile that holds those texels already, made of the colors
//   the ROM stores (src/background_colors.cpp), where Background Colors is Full Color.
// - board_back_quad: a texture the game loaded, as a textured quad at its place on the map.
// - board_back_archive: where a tile in one of a game's slots past its own is read to and decompressed from, its own
//   buffer rather than the game's heap, which the game sized for the tiles it draws under 4:3. Held to a few tiles past
//   4:3 on their way at a time on the heap, the tiles a wider picture needs at once on a cut or a zoom out (most of
//   21:9's 88 when the board's camera zooms out from a close-up, as Mario Party 2's does from Pirate Land's ship)
//   came a few a frame, and the window's sides were black for 1-3 frames until they had.
//
// A tile is 6 KB of 16-bit texels, more than TMEM's 4 KB, so it is loaded in two parts. Bilinear filtering (Mario
// Party 2's and 3's backgrounds; Mario Party 1 draws its tiles point-sampled) blends the texel at a coordinate with the
// one past it, and at a part's last texel row or column the one past it isn't in TMEM, so the game's own loads, a part
// alone, clamped or mirrored, drew the last texel flat and then the next part's first texel in a hard step. At a
// console's 320x240 that is a row of pixels; at a high resolution it is a straight line along every part's and tile's
// edge across a smoothly filtered picture, the more visible as the board's zoom or the camera moves it. So each part is
// loaded with the row and the column past it: the tile's own row, or the first row of the tile below, and the first
// texels of each row of the tile to the right, loaded into the TMEM line's columns past the part's 64.
//
// A map that reaches no further than 4:3's sides (a board's opening scene, where the order of play is decided, is one
// of 320x240) leaves black at the window's sides, as the game has nothing beside it to draw. The picture is 4:3 then,
// and what else a wider picture draws out to the window's edges keeps to 4:3 with it, rather than over the black: a
// camera's view (camera_view.c) and the board's HUD (src/hud.cpp, told through the native recomp_hud_widest). It is
// 4:3 for a frame whose background says so, from the map's whole width and not the tiles loaded, so that a board whose
// tiles past 4:3 are still on their way stays wide, and until a frame after the last such background, so that a
// screen without one (a minigame) is drawn as wide as the window. A scene the game draws no wider than an aspect of its
// own whatever its background (board_back_scene_widest) is drawn no wider than that as long as it plays: 4:3 for a 2D
// picture of 320x240 behind its 3D or a stage built only as wide as 4:3, wider for a stage whose 3D ends short of a
// wide window's edges, its camera's view stopping where the stage does and black past it.
//
// A game's patch may zoom such a map about the screen's middle until it reaches the window's sides, its shape kept and
// its top and bottom cut off by as much (board_back_view's scale), where the map is only scenery (Mario Party's
// order-of-play scene). Zoomed, it reaches past 4:3, but the picture stays 4:3 when the patch says so
// (board_back_zoom_held): what is drawn over the map keeps its 4:3 size and place, and the map alone fills the sides.
//
// RT64 reads extended commands only after a gEXEnable in the same display list (it forgets it at each list's start).

#define SCREEN_W 320
#define SCREEN_H 240
// A scroll further than this on the map between two frames is a cut.
#define CUT_X 64
#define CUT_Y 48
#define LISTS 8
#define SCROLL_GROUP 0x4D504247
#define TILE_WIDTH 64
#define TILE_HEIGHT 48
// A part's rows, and in TMEM a line of a part's 64 texels and the one past them, rounded up to TMEM's 64-bit words:
// 25 lines of 68 texels, 3400 of its 4096 bytes. A loaded row past the part lands on an even line (24), as the line
// it is loaded from does, so the way TMEM swaps the words of odd lines agrees.
#define PART_ROWS 24
#define LINE_WORDS (68 * 2 / 8)
#define RIGHT_COLUMNS 4
// How far a map may reach past 4:3's sides, in the screen's pixels, and still leave its picture 4:3: a pixel, since
// Mario Party 2 and 3 draw a board's map half a pixel right of the screen's pixels (their 3D's viewport centred at
// 159.5). A map of the screen's size they draw on the whole pixels, from 0 to 320 (a game's left_edge says why: from
// 0.5 to 320.5 the tiles left a black strip at the picture's left edge), but a map their patch draws as the game does
// would sit right on a half pixel's limit, where a float's rounding would decide.
#define EDGE 1.0f
#define WIDEST_4X3 (4.0f / 3.0f)

void guOrtho(Mtx* m, f32 l, f32 r, f32 b, f32 t, f32 n, f32 f, f32 scale);
void guMtxF2L(float mf[4][4], Mtx* m);
// src/hud.cpp's: the widest the frame's picture is drawn.
void recomp_hud_widest(f32 widest);
// src/aspect_ratio.cpp's: the picture's width over its height, 4:3 at least.
f32 mp_aspect_ratio(void);

// A list is drawn while the frames after it are built, so there are more of them than the game's frames in flight.
static Gfx lists[LISTS][BOARD_BACK_COMMANDS];
static Vtx corners[LISTS][BOARD_BACK_CORNERS];
static Mtx scrolls[LISTS];
static s32 list_index;
static Gfx* list;
// Whether this frame's tiles are blended over the frame before's picture (board_back_begin_blended).
static s32 blended;
static Vtx* next_corner;
// The screen's 320x240 to the clip space's -1..1, as guOrtho makes it at PROJECTION_SCALE: guMtxF2L truncates to 16.16
// fixed point, which at a scale of 1 made x's 2 / 320 (409.6 / 65536) 409 / 65536, so a map from 0 to 320 was drawn to
// 319.53: a black column at the picture's right edge, at 4:3 and at a window's own edge zoomed (y's 2 / 240 lost 0.06 of
// a pixel). At 480 every entry is a whole number (3, -4, -480, 480): the same projection, exact.
#define PROJECTION_SCALE 480.0f
static Mtx projection;
// A quarter of a pixel to a unit, for the black past a wipe placed finer than the tiles' pixels.
static Mtx quarter;
static s32 quarter_made;
static Vp viewport = { { { SCREEN_W * 2, SCREEN_H * 2, G_MAXZ / 2, 0 }, { SCREEN_W * 2, SCREEN_H * 2, G_MAXZ / 2, 0 } } };
// The view the frame before drew at, to tell a cut from a pan.
static f32 last_left, last_top, last_scale;
static s32 last_mirrored;
// The views the game picked tiles for (board_back_area): the latest, and the one before it in an earlier frame. They
// are the game's own views, never one a patch zoomed for the window's picture as it passes board_back_view, so the
// tiles picked, and the heap they take, are the same whatever the window's shape (online play, docs/netplay.md).
typedef struct {
    f32 left, top, scale;
    s32 mirrored;
    s32 frame;
    s32 set;
} PickedView;
static PickedView picked_latest, picked_before;
// The next view cuts, whatever its move (board_back_cut).
static s32 cut_next;
// The process scheduler's frames, the last one a background said the picture is 4:3 in, and what src/hud.cpp was told.
static s32 frame;
static s32 frame_4x3 = -2;
static f32 told_widest;
// The widest the scene playing is drawn, as the game last said: 0 for the window's width.
static f32 scene_widest;
// A tile's compressed bytes, for each of a game's slots past its own: no larger than its texels.
static u8 archives[BOARD_BACK_ARCHIVES][TILE_WIDTH * TILE_HEIGHT * 2] __attribute__((aligned(16)));

f32 board_back_widest(void) {
    return (frame - frame_4x3 <= 1) ? WIDEST_4X3 : scene_widest;
}

s32 board_back_4x3(void) {
    f32 widest = board_back_widest();

    return (widest > 0.0f) && (widest <= WIDEST_4X3);
}

// Whether a zoomed map no wider than 4:3 still makes the picture 4:3 (board_back_zoom_held).
static s32 zoom_held;

void board_back_zoom_held(s32 held) {
    zoom_held = held;
}

s32 board_back_sides_filled(void) {
    return zoom_held && board_back_4x3();
}

void board_back_scene_widest(f32 widest) {
    scene_widest = widest;
}

// How much wider than the window a widened stage is made: its widest is measured at a far edge on a few shots, and a
// camera may turn a little.
#define STAGE_SPARE 1.1f

f32 board_back_stage_widened_at(f32 widest, f32 aspect) {
    f32 times = aspect * STAGE_SPARE / widest;

    if (times < 1.0f) {
        times = 1.0f;
    }
    board_back_scene_widest(widest * times);
    return times;
}

f32 board_back_stage_widened(f32 widest) {
    return board_back_stage_widened_at(widest, mp_aspect_ratio());
}

// src/hud.cpp told of a change.
static void tell_widest(void) {
    f32 widest = board_back_widest();

    if (widest != told_widest) {
        told_widest = widest;
        recomp_hud_widest(widest);
    }
}

void board_back_frame(void) {
    frame++;
    tell_widest();
}

// Whether RT64 draws frames between the last frame's view and this one, or this is a cut.
static s32 pans_from(f32 last_left, f32 last_top, f32 last_scale, s32 last_mirrored, f32 left, f32 top, f32 scale,
                     s32 mirrored) {
    // A zoom as the game animates one is a pan's few percent a frame.
    return (mirrored == last_mirrored) && (scale <= last_scale * 1.25f) && (last_scale <= scale * 1.25f) &&
           (left - last_left <= CUT_X) && (last_left - left <= CUT_X) && (top - last_top <= CUT_Y) &&
           (last_top - top <= CUT_Y);
}

// Whether this view pans from the one the frame before drew at.
static s32 pans(f32 left, f32 top, f32 scale, s32 mirrored) {
    return pans_from(last_left, last_top, last_scale, last_mirrored, left, top, scale, mirrored);
}

// The map under a view's picture, side pixels past 320 on each side: a screen x is scale * (x - left), or mirrored,
// scale * (320 - (x - left)).
static void view_area(f32 left, f32 top, f32 scale, s32 mirrored, f32 side, f32 area[4]) {
    area[0] = mirrored ? (left + SCREEN_W - (SCREEN_W + side) / scale) : (left - side / scale);
    area[1] = top;
    area[2] = area[0] + (SCREEN_W + 2 * side) / scale;
    area[3] = top + SCREEN_H / scale;
}

void board_back_area(f32 left, f32 top, f32 scale, s32 mirrored, f32 side, f32 area[4]) {
    f32 last[4];

    if (picked_latest.set && (picked_latest.frame != frame)) {
        picked_before = picked_latest;
    }
    picked_latest.left = left;
    picked_latest.top = top;
    picked_latest.scale = scale;
    picked_latest.mirrored = mirrored;
    picked_latest.frame = frame;
    picked_latest.set = TRUE;

    view_area(left, top, scale, mirrored, side, area);
    // A frame between two draws the map's place at a picture's edge somewhere between the two's, as RT64 moves and
    // zooms the scroll's matrix by the same part of the way.
    if (picked_before.set && pans_from(picked_before.left, picked_before.top, picked_before.scale,
                                       picked_before.mirrored, left, top, scale, mirrored)) {
        view_area(picked_before.left, picked_before.top, picked_before.scale, picked_before.mirrored, side, last);
        area[0] = (last[0] < area[0]) ? last[0] : area[0];
        area[1] = (last[1] < area[1]) ? last[1] : area[1];
        area[2] = (last[2] > area[2]) ? last[2] : area[2];
        area[3] = (last[3] > area[3]) ? last[3] : area[3];
    }
}

// A 21:9 picture's side and a 32:9 one's, in the game's pixels: 120 times the shape less 160, rounded up.
#define LEAST_SIDE 120.0f
#define MOST_SIDE 267.0f

f32 board_back_side(f32 aspect) {
    f32 side = SCREEN_H / 2 * aspect - SCREEN_W / 2;

    if (side < LEAST_SIDE) {
        side = LEAST_SIDE;
    }
    if (side > MOST_SIDE) {
        side = MOST_SIDE;
    }
    return side;
}

s32 board_back_columns(f32 side) {
    // The picture's width, a pan's most (CUT_X), and the part of a tile its left edge may fall past the first column's.
    s32 pixels = SCREEN_W + (s32)(2.0f * side) + 1 + CUT_X + TILE_WIDTH - 1;

    return (pixels + TILE_WIDTH - 1) / TILE_WIDTH;
}

static Gfx** begin(Gfx** game_gfx, s32 see_through) {
    list = lists[list_index];
    next_corner = corners[list_index];
    blended = see_through;
    gSPDisplayList((*game_gfx)++, list);

    gEXEnable(list++);
    gEXPushScissor(list++);
    gEXSetScissor(list++, G_SC_NON_INTERLACE, G_EX_ORIGIN_LEFT, G_EX_ORIGIN_RIGHT, 0, 0, 0, SCREEN_H);
    if (blended) {
        return &list;
    }

    gDPPipeSync(list++);
    gEXPushOtherMode(list++);
    gEXPushFillColor(list++);
    gDPSetCycleType(list++, G_CYC_FILL);
    gDPSetRenderMode(list++, G_RM_NOOP, G_RM_NOOP2);
    gDPSetFillColor(list++, (GPACK_RGBA5551(0, 0, 0, 1) << 16) | GPACK_RGBA5551(0, 0, 0, 1));
    gEXSetRectAlign(list++, G_EX_ORIGIN_CENTER, G_EX_ORIGIN_CENTER, -SCREEN_W * 4, 0, SCREEN_W * 4, SCREEN_H * 4);
    gDPFillRectangle(list++, 0, 0, 0, 0);
    gEXSetRectAlign(list++, G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, 0, 0, 0, 0);
    gDPPipeSync(list++);
    gEXPopFillColor(list++);
    gEXPopOtherMode(list++);
    return &list;
}

Gfx** board_back_begin(Gfx** game_gfx) {
    return begin(game_gfx, FALSE);
}

Gfx** board_back_begin_blended(Gfx** game_gfx) {
    return begin(game_gfx, TRUE);
}

static void black_beside(Gfx** gfx, f32 map_left, f32 map_right);

void board_back_view(Gfx** gfx, f32 left, f32 top, f32 scale, s32 mirrored, s32 map_width) {
    Mtx* scroll = &scrolls[list_index];
    f32 m[4][4];
    f32 map_left, map_right;
    s32 i, j;

    if (projection.m[0][0] == 0) {
        guOrtho(&projection, 0, SCREEN_W, SCREEN_H, 0, -1, 1, PROJECTION_SCALE);
    }
    gEXPushViewport((*gfx)++);
    gSPViewport((*gfx)++, &viewport);
    gEXPushProjectionMatrix((*gfx)++);
    // The map's projection in a group of its own, of no ID and its aspect adjusted to the window's, in place of the one
    // on top of RT64's stack (board_back_end puts RT64's own back, as RT64 can't take a projection's group off again).
    gEXMatrixGroup((*gfx)++, G_EX_ID_IGNORE, G_EX_INTERPOLATE_SIMPLE, G_EX_NOPUSH, G_MTX_PROJECTION, G_EX_COMPONENT_SKIP,
                   G_EX_COMPONENT_SKIP, G_EX_COMPONENT_SKIP, G_EX_COMPONENT_SKIP, G_EX_COMPONENT_SKIP,
                   G_EX_COMPONENT_SKIP, G_EX_COMPONENT_SKIP, G_EX_ORDER_LINEAR, G_EX_EDIT_NONE, G_EX_ASPECT_ADJUST,
                   G_EX_COMPONENT_SKIP, G_EX_COMPONENT_SKIP);
    gSPMatrix((*gfx)++, &projection, G_MTX_PROJECTION | G_MTX_LOAD | G_MTX_NOPUSH);
    gEXPushGeometryMode((*gfx)++);
    gSPClearGeometryMode((*gfx)++, G_ZBUFFER | G_CULL_BOTH | G_LIGHTING | G_FOG | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR);
    gSPSetGeometryMode((*gfx)++, G_SHADE | G_SHADING_SMOOTH);
    gSPTexture((*gfx)++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);

    // The map's (x, y) at (scale * (x - left), scale * (y - top)), or mirrored, at (scale * (320 - (x - left)), ...).
    for (i = 0; i < 4; i++) {
        for (j = 0; j < 4; j++) {
            m[i][j] = 0;
        }
    }
    m[0][0] = mirrored ? -scale : scale;
    m[1][1] = scale;
    m[2][2] = 1;
    m[3][0] = mirrored ? (scale * (SCREEN_W + left)) : (-scale * left);
    m[3][1] = -scale * top;
    m[3][3] = 1;
    guMtxF2L(m, scroll);

    // The map's sides on the screen.
    map_left = m[3][0];
    map_right = m[0][0] * map_width + m[3][0];
    if (map_left > map_right) {
        f32 swap = map_left;
        map_left = map_right;
        map_right = swap;
    }
    if ((map_width > 0) && (((map_left >= -EDGE) && (map_right <= SCREEN_W + EDGE)) ||
                            (zoom_held && (scale > 1.0f) && (map_width <= SCREEN_W)))) {
        frame_4x3 = frame;
    } else {
        frame_4x3 = frame - 2;
    }
    tell_widest();
    if (blended && (map_width > 0)) {
        black_beside(gfx, map_left, map_right);
    }
    if (!cut_next && pans(left, top, scale, mirrored)) {
        gEXMatrixGroupDecomposed((*gfx)++, SCROLL_GROUP, G_EX_PUSH, G_MTX_MODELVIEW, G_EX_COMPONENT_INTERPOLATE,
                                 G_EX_COMPONENT_SKIP, G_EX_COMPONENT_INTERPOLATE, G_EX_COMPONENT_SKIP,
                                 G_EX_COMPONENT_SKIP, G_EX_COMPONENT_SKIP, G_EX_COMPONENT_SKIP, G_EX_ORDER_LINEAR,
                                 G_EX_EDIT_NONE, G_EX_COMPONENT_SKIP, G_EX_COMPONENT_SKIP);
    } else {
        gEXMatrixGroupNoInterpolate((*gfx)++, G_EX_PUSH, G_MTX_MODELVIEW, G_EX_EDIT_NONE);
    }
    last_left = left;
    last_top = top;
    last_scale = scale;
    last_mirrored = mirrored;
    cut_next = FALSE;
    gSPMatrix((*gfx)++, scroll, G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_PUSH);
}

s32 board_back_pans(f32 left, f32 top, f32 scale, s32 mirrored) {
    return pans(left, top, scale, mirrored);
}

void board_back_cut(void) {
    cut_next = TRUE;
}

static void corner(Vtx* v, s32 x, s32 y, s32 s, s32 t) {
    v->v.ob[0] = x;
    v->v.ob[1] = y;
    v->v.ob[2] = 0;
    v->v.flag = 0;
    // RT64 reads a texel as a coordinate over 64 at gSPTexture's 0xFFFF.
    v->v.tc[0] = s << 6;
    v->v.tc[1] = t << 6;
    v->v.cn[0] = v->v.cn[1] = v->v.cn[2] = v->v.cn[3] = 0xFF;
}

void board_back_quad(Gfx** gfx, s32 x, s32 y, s32 width, s32 height, s32 s, s32 t) {
    Vtx* v = next_corner;

    if (v + 4 > corners[list_index] + BOARD_BACK_CORNERS) {
        return;
    }
    next_corner += 4;
    corner(&v[0], x, y, s, t);
    corner(&v[1], x + width, y, s + width, t);
    corner(&v[2], x + width, y + height, s + width, t + height);
    corner(&v[3], x, y + height, s, t + height);
    gSPVertex((*gfx)++, v, 4, 0);
    gSP2Triangles((*gfx)++, 0, 1, 2, 0, 0, 2, 3, 0);
}

// rows rows of a 64-texel-wide image from its row from, columns 0 to last_column, into TMEM from line line, column column.
static void load(Gfx** gfx, void* image, s32 from, s32 rows, s32 last_column, s32 line, s32 column) {
    gDPSetTextureImage((*gfx)++, G_IM_FMT_RGBA, G_IM_SIZ_16b, TILE_WIDTH, image);
    gDPSetTile((*gfx)++, G_IM_FMT_RGBA, G_IM_SIZ_16b, LINE_WORDS, line * LINE_WORDS + column * 2 / 8, G_TX_LOADTILE, 0,
               G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOLOD);
    gDPLoadSync((*gfx)++);
    gDPLoadTile((*gfx)++, G_TX_LOADTILE, 0, from << G_TEXTURE_IMAGE_FRAC, last_column << G_TEXTURE_IMAGE_FRAC,
                (from + rows - 1) << G_TEXTURE_IMAGE_FRAC);
}

void board_back_tile(Gfx** gfx, s32 x, s32 y, void* tile, void* right, void* below, void* below_right) {
    s32 part, top, rows;

    for (part = 0; part < 2; part++) {
        top = part * PART_ROWS;
        // The part's rows and the one past them: the tile's own, or the first of the tile below's.
        rows = (top + PART_ROWS < TILE_HEIGHT) ? (PART_ROWS + 1) : (TILE_HEIGHT - top);
        load(gfx, tile, top, rows, TILE_WIDTH - 1, 0, 0);
        if ((rows <= PART_ROWS) && (below != NULL)) {
            load(gfx, below, 0, 1, TILE_WIDTH - 1, PART_ROWS, 0);
        }
        if (right != NULL) {
            load(gfx, right, top, rows, RIGHT_COLUMNS - 1, 0, TILE_WIDTH);
            if (rows <= PART_ROWS) {
                // The corner: the tile below's right neighbour's, or the right one's last row if there is none.
                load(gfx, (below_right != NULL) ? below_right : right, (below_right != NULL) ? 0 : TILE_HEIGHT - 1, 1,
                     RIGHT_COLUMNS - 1, PART_ROWS, TILE_WIDTH);
            }
        }
        gDPPipeSync((*gfx)++);
        gDPSetTile((*gfx)++, G_IM_FMT_RGBA, G_IM_SIZ_16b, LINE_WORDS, 0, G_TX_RENDERTILE, 0, G_TX_NOMIRROR | G_TX_CLAMP,
                   G_TX_NOMASK, G_TX_NOLOD, G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOLOD);
        // Clamped to the texels loaded: a tile at the map's edge, or the grid's, ends on its own last row or column.
        gDPSetTileSize((*gfx)++, G_TX_RENDERTILE, 0, 0, (TILE_WIDTH - (right == NULL)) << G_TEXTURE_IMAGE_FRAC,
                       (PART_ROWS - ((rows <= PART_ROWS) && (below == NULL))) << G_TEXTURE_IMAGE_FRAC);
        board_back_quad(gfx, x, y + top, TILE_WIDTH, PART_ROWS, 0, 0);
    }
}

// The full colors' picture of a tile: 65x49 texels of 32 bits, its lines 68, the last row and column those of the tiles
// past it (src/background_tiles.cpp). TMEM holds 15 lines of 65, so a tile is drawn in four parts of 12 rows, each with
// the row past it.
#define COLOR_LINE 68
#define COLOR_ROWS 12
#define COLOR_LINE_WORDS (((TILE_WIDTH + 1) * 2 + 7) >> 3)

static BoardBackColorsOf colors_of;
static BoardBackColors colors;

void board_back_colors(BoardBackColorsOf of) {
    colors_of = of;
}

void board_back_tile_around(Gfx** gfx, s32 x, s32 y, void* const around[9]) {
    u8* picture = NULL;
    s32 top;

    if (colors_of != NULL) {
        colors.frame = frame;
        picture = colors_of(around, &colors);
    }
    if (picture == NULL) {
        board_back_tile(gfx, x, y, around[4], around[5], around[7], around[8]);
        return;
    }
    // The pictures lie past the first 16 MB, and RT64 takes an address as 24 bits, as the console does, unless told that it
    // is whole.
    gEXSetRDRAMExtended((*gfx)++, 1);
    gDPSetTextureImage((*gfx)++, G_IM_FMT_RGBA, G_IM_SIZ_32b, COLOR_LINE, picture);
    gEXSetRDRAMExtended((*gfx)++, 0);
    for (top = 0; top < TILE_HEIGHT; top += COLOR_ROWS) {
        gDPPipeSync((*gfx)++);
        gDPSetTile((*gfx)++, G_IM_FMT_RGBA, G_IM_SIZ_32b, COLOR_LINE_WORDS, 0, G_TX_LOADTILE, 0,
                   G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK,
                   G_TX_NOLOD);
        gDPLoadSync((*gfx)++);
        gDPLoadTile((*gfx)++, G_TX_LOADTILE, 0, top << G_TEXTURE_IMAGE_FRAC, TILE_WIDTH << G_TEXTURE_IMAGE_FRAC,
                    (top + COLOR_ROWS) << G_TEXTURE_IMAGE_FRAC);
        gDPPipeSync((*gfx)++);
        gDPSetTile((*gfx)++, G_IM_FMT_RGBA, G_IM_SIZ_32b, COLOR_LINE_WORDS, 0, G_TX_RENDERTILE, 0,
                   G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK,
                   G_TX_NOLOD);
        gDPSetTileSize((*gfx)++, G_TX_RENDERTILE, 0, 0, TILE_WIDTH << G_TEXTURE_IMAGE_FRAC,
                       COLOR_ROWS << G_TEXTURE_IMAGE_FRAC);
        board_back_quad(gfx, x, y + top, TILE_WIDTH, COLOR_ROWS, 0, 0);
    }
}

void* board_back_archive(s32 extra, u32 size) {
    return ((extra >= 0) && (extra < BOARD_BACK_ARCHIVES) && (size <= sizeof(archives[0]))) ? archives[extra] : NULL;
}

s32 board_back_own_archive(void* bytes) {
    return ((u8*)bytes >= &archives[0][0]) && ((u8*)bytes < &archives[BOARD_BACK_ARCHIVES][0]);
}

// Where a scissor's edge, origin and offset as gEXSetScissor takes them, falls in the tiles' picture: board_back_view's
// 320x240 widened as far as the window is, in quarter pixels. An edge with an origin is that fraction across the window,
// whose middle is the picture's, and its offset is in the picture's pixels; one without is on the 320x240.
static s32 picture_x(u16 origin, s32 x) {
    if (origin == G_EX_ORIGIN_NONE) {
        return x * 4;
    }
    return (s32)((SCREEN_W / 2 + ((f32)origin / G_EX_ORIGIN_RIGHT - 0.5f) * SCREEN_H * mp_aspect_ratio() + x) * 4.0f);
}

static void black_quad(Gfx** gfx, s32 left, s32 top, s32 right, s32 bottom) {
    Vtx* v = next_corner;

    if ((left >= right) || (top >= bottom) || (v + 4 > corners[list_index] + BOARD_BACK_CORNERS)) {
        return;
    }
    next_corner += 4;
    corner(&v[0], left, top, 0, 0);
    corner(&v[1], right, top, 0, 0);
    corner(&v[2], right, bottom, 0, 0);
    corner(&v[3], left, bottom, 0, 0);
    gSPVertex((*gfx)++, v, 4, 0);
    gSP2Triangles((*gfx)++, 0, 1, 2, 0, 0, 2, 3, 0);
}

// Black quads in the tiles' picture, in quarter pixels: count of them, each left, top, right and bottom.
static void black_quads(Gfx** gfx, s32 quads[][4], s32 count) {
    s32 i;

    if (!quarter_made) {
        f32 m[4][4];
        s32 i, j;

        for (i = 0; i < 4; i++) {
            for (j = 0; j < 4; j++) {
                m[i][j] = (i == j) ? ((i < 2) ? 0.25f : 1.0f) : 0.0f;
            }
        }
        guMtxF2L(m, &quarter);
        quarter_made = TRUE;
    }
    gEXMatrixGroupNoInterpolate((*gfx)++, G_EX_PUSH, G_MTX_MODELVIEW, G_EX_EDIT_NONE);
    gSPMatrix((*gfx)++, &quarter, G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_PUSH);
    gDPPipeSync((*gfx)++);
    gEXPushOtherMode((*gfx)++);
    gEXPushCombineMode((*gfx)++);
    gEXPushPrimColor((*gfx)++);
    gDPSetCycleType((*gfx)++, G_CYC_1CYCLE);
    gDPSetRenderMode((*gfx)++, G_RM_OPA_SURF, G_RM_OPA_SURF2);
    gDPSetCombineMode((*gfx)++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
    gDPSetPrimColor((*gfx)++, 0, 0, 0, 0, 0, 255);
    for (i = 0; i < count; i++) {
        black_quad(gfx, quads[i][0], quads[i][1], quads[i][2], quads[i][3]);
    }
    gDPPipeSync((*gfx)++);
    gEXPopPrimColor((*gfx)++);
    gEXPopCombineMode((*gfx)++);
    gEXPopOtherMode((*gfx)++);
    gSPPopMatrix((*gfx)++, G_MTX_MODELVIEW);
    gEXPopMatrixGroup((*gfx)++, G_MTX_MODELVIEW);
}

// Black past a closing wipe's scissor over the tiles: left of it, right of it, above and below it, out past the window's
// edges.
static void black_past(Gfx** gfx, u16 origins[2], s32 edges[4]) {
    s32 far = SCREEN_W * 4 * 2;
    s32 quads[4][4] = {
        { -far, 0, picture_x(origins[0], edges[0]), SCREEN_H * 4 },
        { picture_x(origins[1], edges[2]), 0, SCREEN_W * 4 + far, SCREEN_H * 4 },
        { -far, 0, SCREEN_W * 4 + far, edges[1] * 4 },
        { -far, edges[3] * 4, SCREEN_W * 4 + far, SCREEN_H * 4 },
    };

    black_quads(gfx, quads, 4);
}

// Black past the map's sides on the screen (board_back_view's), out past the window's edges, before tiles blended over
// the frame before's picture: past the map there are no tiles, and the window's sides would keep what an earlier frame
// left there. Drawn where this frame's view puts the map's sides, not moved with the scroll between frames: the window
// is past a map's side only for a map narrower than it, which a board's camera keeps in the picture's middle.
static void black_beside(Gfx** gfx, f32 map_left, f32 map_right) {
    s32 far = SCREEN_W * 4 * 2;
    s32 quads[2][4] = {
        { -far, 0, (s32)(map_left * 4.0f), SCREEN_H * 4 },
        { (s32)(map_right * 4.0f), 0, SCREEN_W * 4 + far, SCREEN_H * 4 },
    };

    black_quads(gfx, quads, 2);
}

void board_back_end(Gfx** gfx) {
    u16 origins[2];
    s32 edges[4];

    if (camera_view_wipe(origins, edges)) {
        black_past(gfx, origins, edges);
    }
    gSPPopMatrix((*gfx)++, G_MTX_MODELVIEW);
    gEXPopMatrixGroup((*gfx)++, G_MTX_MODELVIEW);
    // RT64's own group for a projection, as its stack starts with, in place of the map's: each component interpolated
    // its own way, the projection paired with the one in its place in the frame before. gEXPopMatrixGroup can't take
    // the map's off: it puts its proj bit in the command's second word, keeping only G_MTX_PROJECTION's bit 0 (F3DEX2's
    // is 0x04), where RT64 reads it from the first word's bit 8, the opcode's, so every pop is a modelview's. A pop of
    // the map's projection's group here took the modelview's group the caller was in off, and the projection's group of
    // no ID stayed on top, so the projection gEXPopProjectionMatrix puts back was in it until a camera's own group took
    // its place: RT64 pairs a projection of no ID with nothing, and what it drew moved at the game's rate, not the
    // display's.
    gEXMatrixGroup((*gfx)++, G_EX_ID_AUTO, G_EX_INTERPOLATE_DECOMPOSE, G_EX_NOPUSH, G_MTX_PROJECTION, G_EX_COMPONENT_AUTO,
                   G_EX_COMPONENT_AUTO, G_EX_COMPONENT_AUTO, G_EX_COMPONENT_AUTO, G_EX_COMPONENT_AUTO, G_EX_COMPONENT_SKIP,
                   G_EX_COMPONENT_AUTO, G_EX_ORDER_AUTO, G_EX_EDIT_NONE, G_EX_ASPECT_AUTO, G_EX_COMPONENT_SKIP,
                   G_EX_COMPONENT_AUTO);
    gEXPopGeometryMode((*gfx)++);
    gEXPopProjectionMatrix((*gfx)++);
    gEXPopViewport((*gfx)++);
    camera_view_span(gfx);
    gEXPopScissor((*gfx)++);
    gSPEndDisplayList((*gfx)++);
    list_index = (list_index + 1) % LISTS;
}
