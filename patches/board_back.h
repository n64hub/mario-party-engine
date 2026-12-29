#ifndef BOARD_BACK_H
#define BOARD_BACK_H

// A board's background drawn past 4:3 and moving with the board's 3D at the display's rate (board_back.c says how).
// A game's patch of the function that draws the background's tiles picks the tiles under a picture wider than 4:3 and
// draws them through these, in this order:
//
//     board_back_area(left, top, scale, mirrored, side, area);   the map to pick the tiles of
//     gfx = board_back_begin(&game_gfx);           its own list, black behind it, a scissor to the window's edges
//                                                  (board_back_begin_blended for see-through tiles)
//     ...the game's own modes and combiner...
//     board_back_cut();                            where the camera whose 3D stands on the map cut (board_back_pans)
//     board_back_view(gfx, left, top, scale, mirrored, map_width);
//     ...for each tile: board_back_tile (or the game's texture load, then board_back_quad)...
//     board_back_end(gfx);

// The most commands and corners a frame's tiles may take: up to 40 commands and 16 corners a tile, for the 164 tiles
// Mario Party 3 draws at the most, a 32:9 picture's 128 (BOARD_BACK_COLUMNS of 8) while one bank of 36 fades into
// another.
#define BOARD_BACK_COMMANDS 8192
#define BOARD_BACK_CORNERS 3072

// The map (x0, y0, x1, y1) under a picture side pixels wider than 320 on each side, at this view and every view RT64
// draws between the last frame's and it, unless the view jumped (a cut). Before board_back_view. The view is the
// game's own, as it scrolls the map, never zoomed for the window's picture: the tiles it picks stay in the game's heap,
// which must be the same whatever the window's shape (online play, docs/netplay.md), and the last frame's view is the
// last one given here, not board_back_view's.
void board_back_area(f32 left, f32 top, f32 scale, s32 mirrored, f32 side, f32 area[4]);
// The side board_back_area takes for a window of shape aspect, its width over its height: as far past 320 as the window
// shows, a 21:9 picture's 120 at the least and a 32:9 one's 267 at the most (a window wider still is black past it). And
// the columns of tiles that cover a picture with that side at a scale of 1 or more wherever a tile's edge falls in it,
// and the frame before's a pan away: 11 up to 21:9, BOARD_BACK_COLUMNS at 32:9. The tiles picked are the game's state,
// so aspect is the shape the game plays by (mp_play_aspect_ratio), which every copy in a match agreed, never the window's.
#define BOARD_BACK_COLUMNS 16
f32 board_back_side(f32 aspect);
s32 board_back_columns(f32 side);
Gfx** board_back_begin(Gfx** game_gfx);
// board_back_begin for tiles the game draws see-through (its alpha under 255): no black behind them, so that they blend
// over the picture the frame before left, as on a console, and black only past the map's sides.
Gfx** board_back_begin_blended(Gfx** game_gfx);
// The map's (left, top) at the picture's left edge (or its right edge, mirrored), the map drawn at scale times its size.
// map_width is the whole map's width in its pixels, the tiles not loaded yet included.
void board_back_view(Gfx** gfx, f32 left, f32 top, f32 scale, s32 mirrored, s32 map_width);
// Whether the map at this view pans from board_back_view's last one, so RT64 draws it moved partway in a frame between
// (1), or cuts (0): moved more than a tile or zoomed more than 25% in a frame. And the next board_back_view cutting
// whatever its move. The map and the 3D standing on it are one picture, so they cut together: a game whose camera
// tells the engine its cuts (src/model_ids.cpp's mp_model_camera) hands the map's verdict to the camera and takes the
// camera's back (mp_model_camera_backdrop) before board_back_view, and calls board_back_cut where the camera cut.
s32 board_back_pans(f32 left, f32 top, f32 scale, s32 mirrored);
void board_back_cut(void);
// A 64x48 tile of 16-bit RGBA texels at (x, y) on the map, and the tiles to its right, below it and below and to its
// right on the map (NULL where there is none), whose edge texels it is filtered with.
void board_back_tile(Gfx** gfx, s32 x, s32 y, void* tile, void* right, void* below, void* below_right);
// board_back_tile in the background's full colors (src/background_colors.cpp), where Background Colors is Full Color and
// they are known. around is the tile and the eight around it on the map, a row at a time from the one above and to its
// left (NULL where there is none). A game's patch says once, before it draws, how to ask for a tile's 32-bit pixels
// (board_back_colors): a function that calls recomp_background_colors, src/background_tiles.cpp's native, which the
// game's patches/syms.ld gives an address to call it by. Before that, or with no such pixels, it is board_back_tile.
typedef struct {
    u32 pictures;
    s32 frame;
} BoardBackColors;
typedef u8* (*BoardBackColorsOf)(void* const* around, BoardBackColors* colors);
void board_back_colors(BoardBackColorsOf colors_of);
void board_back_tile_around(Gfx** gfx, s32 x, s32 y, void* const around[9]);
// A width x height texture at (x, y) on the map, from its texel (s, t), from the texture the game loaded last.
void board_back_quad(Gfx** gfx, s32 x, s32 y, s32 width, s32 height, s32 s, s32 t);
void board_back_end(Gfx** gfx);

// A tile's compressed bytes as they are read and decompressed, for a game's slots past its own (extra counts from 0,
// fewer than BOARD_BACK_ARCHIVES), in place of the game's heap, which it sized for the tiles under 4:3: a cut or a zoom
// out needs most of the tiles past 4:3 at once, and held to a few at a time on the heap they came over several frames,
// with black at the window's side until they had. NULL for bytes larger than a tile's texels, which take the heap.
#define BOARD_BACK_ARCHIVES 128
void* board_back_archive(s32 extra, u32 size);
// Whether a slot's bytes are board_back_archive's, which the game's heap never frees.
s32 board_back_own_archive(void* bytes);

// The widest the frame's picture is drawn, its width over its height, 0 for the window's width: 4:3 for a background
// that is a map reaching no further than 4:3's sides, as a board's opening scene's is, or else the scene's
// (board_back_scene_widest). A window wider than that is black past it, and the camera's view and the board's HUD stay
// inside it.
f32 board_back_widest(void);
// Whether the frame's picture is 4:3 (board_back_widest).
s32 board_back_4x3(void);
// Whether a map no wider than 4:3 that board_back_view draws zoomed past 4:3's sides is still a 4:3 picture, from a
// game's patch as each scene starts: what is drawn over it, the camera's view and the board's HUD, keeps its 4:3 size
// and place while the map behind fills the window (Mario Party's turn-order scene at a board's start). The game's patch
// tells src/hud.cpp so too (recomp_hud_picture_sides), so that a wipe covers the window.
void board_back_zoom_held(s32 held);
// Whether the frame's picture is 4:3 with such a map filling the window's sides: the camera's scissor is then set from
// the window's centre (patches/camera_view.c), since the map's scissor out to the window's sides makes RT64 draw the
// frame as wide as the window, and a scissor of the screen's then reaches its sides in some of its passes and not in
// others; a split screen's piece goes out to the window's side its scissor is on, in a pass of its own.
s32 board_back_sides_filled(void);
// The widest the scene playing is drawn whatever its background, from a game's patch as each scene starts, 0 for the
// window's width: 4:3 for a background that is a 2D picture as large as the screen or a stage built only as wide as
// 4:3, with nothing past it, and wider for a stage whose 3D ends short of a wide window's edges.
void board_back_scene_widest(f32 widest);
// The screen's lines at its top and bottom and columns at its left and right that a TV's overscan hid, drawn black with
// a 4:3 picture's sides, from a game's patch as each scene starts, 0 for none: for a scene that shows something wrong
// there (src/wipe.cpp). A native, src/wipe.cpp's, which a game's patches/syms.ld gives an address to call it by.
void recomp_picture_overscan(s32 top, s32 bottom, s32 left, s32 right);
// A stage whose 3D ends at widest (its width over its height, where it is narrowest across the scene's play), from a
// game's patch once the stage is made or as it plays: the times the patch makes it wider in x, about its middle under
// the camera, so that it reaches the window's edges with a little to spare (1 in a window no wider), and the scene's
// widest moved out by as much, so a window made wider still is black past it. Only for a stage that looks right wider:
// a sea or a field with nothing standing in it, what stands in it a model apart, not a room's walls, a painted backdrop
// or a model that holds its props too. This one widens it for the window's shape (mp_aspect_ratio).
f32 board_back_stage_widened(f32 widest);
// board_back_stage_widened for the window shape aspect: for a game that plays online, its play aspect
// (mp_play_aspect_ratio, the shape every copy in a match agreed), as the stage's scale stays in the game's memory and
// must be the same on every copy whatever each window's shape (docs/netplay.md, Window shapes in a match).
f32 board_back_stage_widened_at(f32 widest, f32 aspect);
// A new frame, from the process scheduler, once a frame: a picture is 4:3 only while a background says so.
void board_back_frame(void);

#endif
