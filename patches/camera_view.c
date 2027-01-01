#include "patches.h"
#include "rt64_extended_gbi.h"
#include "camera_view.h"
#include "board_back.h"

// What a picture wider than 4:3 needs besides RT64's Aspect Ratio Expand, which widens the 3D: a camera's view drawn to
// the window's edges, its 3D moving with the board's background under it.
//
// - The scissor. Each game sets a camera's scissor before its view is drawn, and RT64 keeps a scissor that stops short
//   of 4:3's edges as far in from the window's, so a board, whose camera keeps the console's overscan border (16, 12,
//   304, 228), drew in a box with black at its sides. A camera whose scissor is the whole screen (its right edge at
//   320, or at 319 as some scenes give it) or that border is drawn to the window's edges (gEXSetScissor, from the left
//   and right): from top to bottom for the border, and between the game's own top and bottom while it animates them, as
//   Mario Party 2's board wipe between turns closes it to a band across the middle. Mario Party 3's wipes it sideways
//   instead, 32 pixels a frame: the left edge goes across to close it, then the right edge to open it again after the
//   camera cuts to the next player. A scissor on those steps with one edge at the border's is widened too, each edge as
//   far across the window as across the border (an origin of that fraction of the window's width), so its 3D keeps its
//   projection and the wipe crosses the window as it crosses the console's screen. RT64 draws a projection's 3D on a
//   viewport as wide as the window only while the scissors of all it draws under that projection, together, span the
//   frame's width, so under a sideways wipe's scissor alone the board's spaces and players were squeezed into 4:3 (to
//   three quarters of their width at 16:9) from the wipe's first step to its last. A triangle of no area, which draws
//   nothing, goes under the open border's scissor before the wipe's is set: the 3D keeps the window's viewport and is
//   still cut at the wipe's edge by its own scissor. RT64 counts a projection or viewport put back as a new one, so
//   after a board's map, which Mario Party 3 draws once the camera's projection and scissor are set and before the
//   characters and the things standing on the board, with a projection and viewport of its own (board_back.c), those
//   were squeezed into 4:3 still: board_back_end draws the triangle again once it has put the camera's back
//   (camera_view_span). So does a clip ratio (gSPClipRatio), which RT64 counts as a new viewport even when it is the
//   one already set: Mario Party 3 calls a list of its own that sets it after the camera's scissor, at the end of the
//   camera's list every model on the board calls before it is drawn, and its characters and the things on the board
//   were squeezed into 4:3 under the wipe for it. The game's patch draws the triangle again after that list
//   (camera_view_span_after), and after the clip ratio its code sets in the main list before it draws the characters
//   (camera_view_span). A screen split between players (a minigame's halves and quarters, at 160) keeps the game's,
//   unless the game's patch widens it (camera_view_split_scissor): each piece's outer edge goes to the window's side and
//   its edge at 160 to the window's middle, its 3D on a viewport the window's width, from its centre (gEXViewport), with
//   the piece's own place in the screen in its projection, as wide as the window over the screen, so a piece drawn
//   from one of the screen's edges and short of the other, as Desert Dash's halves slide in from the whole screen, is
//   drawn where its scissor is at every step. Mario Party's Desert Dash started its race at 16:9 and snapped to 4:3
//   once the halves were drawn. Each piece's projection is in a matrix group of its camera's own ID
//   (SPLIT_PROJECTION_ID), so that RT64 pairs it with that camera's of the frame before alone: with no ID, it paired
//   each with whichever of the frame before's differed least, and a frame between Mario Party 3's in Frigid Bridges drew
//   a quarter halfway to another's camera and place, the course from lower down with black over its top. Every camera
//   keeps the game's while the picture is 4:3
//   (board_back.c: a board's opening scene, whose map is no wider than 4:3, or a scene the game draws at 4:3), so that
//   its 3D, the scene's host and the players among them, keeps inside 4:3 with its background, not out over the black
//   at the window's sides. RT64 fits a pass to 4:3 (each scissor's edges and each 3D view's viewport) only when the
//   scissors of all it draws in it, together, are as wide for their height as the screen, and some frames it starts a
//   pass at a half's camera: Desert Dash's right half, in a pass of its own, kept its 3D squeezed to 4:3 but its
//   scissor the console's, to the window's right edge, and what the game draws past the screen's edge to be cut there
//   (the ground and a tree beyond the half's right side) showed over the black at the window's right. A half or a
//   quarter the game's own scissor cuts (camera_view_scissor) draws a triangle of no area under the whole screen's
//   scissor first, so its pass is the screen's width (split_whole), under a projection of its own, so the half's own
//   projection isn't widened for it. A rectangle there instead, cut by the scissor, had RT64 texture the half's 3D with
//   what was drawn before it. A scene the game draws at 4:3 (board_back_4x3) draws no triangle: the black at its sides,
//   drawn over the frame's end, covers whatever its halves reach past the screen, and with the triangle in its right
//   half's pass, Mario Party 3's Hyper Hydrants drew that half's big flame without its eyes, only green specks of them
//   where the left half's flame had its black eyes. A piece camera_view_split_scissor widens, whose scissor and
//   viewport are the window's own (gEXSetScissor, gEXViewport), is drawn in a pass of its own instead (new_pass), which
//   RT64 widens with that scissor: after the triangle, three of Mario Party 2's Shell Shocked's four quarters, and its
//   winner's view, drew their floors black with coloured dashes in place of the checks, at 4:3 as wider, only the first
//   quarter's right. A half (split_half) draws the triangle in its pass first, so that RT64 fits both halves' passes to
//   4:3, as it fits the last piece's, with the HUD drawn after it: Desert Dash's left half, alone in its pass, was
//   drawn otherwise than its right. A quarter draws none (Shell Shocked's, with the triangle in their own passes, drew
//   their floors black with coloured dashes again): as wide for its height as the screen, its pass is fitted without
//   it. A scene whose right half, after the triangle, had RT64 texture it with what was drawn before it has that half
//   draw none (camera_view_split_right_bare), fitted as the last piece is, with the HUD after it: Mario Party 3's End of
//   the Line drew its right view's lane sign, the 1 on its post by the tunnels, as a square of the screen's own colours
//   in specks, only the left view's sign whole. Only a half from the screen's middle (or a pixel right of it) goes
//   without (SPLIT_BARE_MIDDLE): a piece slid from there keeps the triangle, and End of the Line's right view, slid to
//   no width at the screen's right side as the left player's view takes the screen, drew its sky over the window past
//   4:3's right edge, in a pass RT64 did not fit to 4:3 without it. A scene whose right half slides in from the
//   screen's right side to its middle has that piece go without too (SPLIT_BARE_SLIDING): Mario Party 2's Dungeon
//   Dash's right view, from x 320 down to 160 as its chain slides in, drew its Thwomps as dark rings with the triangle,
//   whole only once the chain reached the middle; that piece, in a pass RT64 does not fit, keeps its origins, as does
//   the left view's edge beside it, so the two meet. While the HUD placement is narrower than the window (16:9 in a 21:9 window), an origin's edge in a fitted pass
//   is at the HUD's side, not the window's, so a fitted piece's outer edges, at the screen's sides, are from the
//   window's centre instead (split_centre_x), and reach the window's sides as a screen's 3D does, as are its inner
//   edges away from the screen's middle (Aces High's winner's quarter, growing); edges on the middle are origins
//   (split_edge). A scene whose 3D in the screen's bottom lines shows what a TV's overscan hid has it cut at
//   the border's bottom edge (camera_view_border_bottom), whatever its camera's scissor, the picture behind it showing
//   there: Mario Party's Mini-Game Stadium results, whose camera draws the whole screen and whose coin columns go on
//   down through the podiums they rise from, past the podiums' feet at that edge, to the screen's last line.
//   A scene drawn no wider than an aspect past 4:3 (board_back_scene_widest: a stage whose 3D ends short of a wide
//   window's edges) has the scissor that would reach the window's edges stop that far from the screen's middle (an
//   origin at the window's centre), so its 3D ends there, with black past it. A scissor that closes the border, as a
//   wipe does, is kept for board_back.c (camera_view_wipe): on a console the game draws a board's background under it
//   too, and the wipe takes the board's map away with its 3D.
//   A sprite the game places on a 3D point of a widened piece, from the point's place on the piece's 4:3 viewport, is
//   moved to where the piece now draws that point (camera_view_split_x, which the game's patch calls): Mario Party's
//   Desert Dash put each team's stick bubble at that point's 4:3 place, toward the window's middle from the team at 16:9
//   (27 of the console's pixels; 133 at 32:9).
// - The 3D past 4:3 alone. RT64 skips a task (a display list the game hands the RSP) whose triangles together cover
//   nothing it counts as drawn: each triangle's box, in the console's pixels, cut to the screen's 4:3 and the scissor.
//   Mario Party 3 draws a board's layers as tasks of their own, each calling the camera's list first, and its View Map
//   draws the characters standing on the board in one: in Chilly Waters, panned so that Peach stood just past 4:3's
//   right edge and the others further right, the whole task was skipped, and she and Yoshi went from the window's right
//   side while their shadows, in a task of their own with something inside 4:3, stayed. A widened camera's list draws a
//   triangle of no area after the list it ends with (camera_view_span_after), put a quarter pixel from the screen's
//   middle (MARK_X, MARK_Y; a triangle of no area on a whole pixel covers nothing), so each task that calls it counts as
//   drawn. Under a sideways wipe the triangle under the open border (span_width) is put there too, as the middle may
//   be past the wipe's edge.
// - The viewport. A board pans its 3D by moving its camera's viewport, as large as the map, by as much as it scrolls
//   the background, and RT64 widens a viewport about the screen's middle: what the viewport moved by was widened too,
//   so a pan moved the board's spaces and characters a third further than the board under them, and a viewport is
//   never interpolated, so between the game's frames the 3D stood still while the background moved. A widened camera
//   has its viewport kept in the middle here, and what it was moved by goes into its projection (an off-centre
//   projection draws the same picture), which RT64 widens as it widens a 3D view (G_EX_ASPECT_ADJUST, on the
//   projection's group without a group of its own) and interpolates. Any other camera's projection goes back to RT64's
//   own choice (G_EX_ASPECT_AUTO), which keeps the 3D of a view that covers less than the frame at its own aspect. A
//   jump of the viewport, as where the board's camera cuts to another place, isn't interpolated, as the background's
//   scroll isn't (board_back.c).
//
// RT64 reads extended commands only after a gEXEnable in the same display list (it forgets it at each list's start),
// and reads one before as the microcode's own command.

#define SCREEN_W 320
// The whole screen's right edge as some scenes give it, at the last pixel and not past it: Mario Party's Bowl Over,
// Tightrope Treachery, Tug o' War and Chance Time set a camera's scissor to (0, 0, 319, 239), as do Mario Party 2's
// Bowl Over, Chance Time and Rainbow Run and Mario Party 3's Frigid Bridges. The console leaves the screen's last
// column undrawn; RT64 kept such a camera's view inside 4:3, beside views of the whole screen that reach the window's
// edges.
#define SCREEN_LAST (SCREEN_W - 1)
#define SCREEN_H 240
// The whole screen's bottom edge as the same scenes give it, at the last line and not past it. The console leaves the
// screen's last line undrawn, which a TV's overscan hid; the window showed it as a strip of the clear colour under the
// 3D, along the window's whole width (Mario Party's Tightrope Treachery, about 9 pixels tall at 3840x2160).
#define SCREEN_LAST_LINE (SCREEN_H - 1)
#define WIDEST_4X3 (4.0f / 3.0f)
#define BORDER_LEFT 16
#define BORDER_TOP 12
#define BORDER_RIGHT 304
#define BORDER_BOTTOM 228
// A scissor 8 pixels inside the screen on each side, under a viewport of the whole screen, over a 2D picture of the
// whole screen: Mario Party 3's opening (opDemoEventSetup), and one of Mario Party 2's overlays (0x48). A TV's overscan
// hid the 8 pixels; the window shows them, the background's picture there beside the 3D cut short of it. A camera with
// it is drawn to the screen's edges while the picture is 4:3, as the opening always is (a scene the game's patch says it
// draws at 4:3); Mario Party 2's overlay, not drawn at 4:3, keeps it.
#define INSET_LEFT 8
#define INSET_TOP 8
#define INSET_RIGHT 312
#define INSET_BOTTOM 232
// The step of a sideways wipe's edge across the border, from one edge to the other in 9.
#define WIPE_STEP 32
// The projections and viewports of the widened cameras, more than the frames in flight use.
#define SHIFTED 16
// Half the width of a split screen's piece's viewport (camera_view_projection), in quarter pixels: 640 pixels to each
// side of the window's centre, past the edges of any window up to 32:9 and more.
#define SPLIT_VIEW (640 * 4)
// The matrix group ID of a split screen's piece's projection, the camera's index added (camera_view_projection): clear
// of G_EX_ID_IGNORE, G_EX_ID_AUTO and the model IDs' ranges (src/model_ids.cpp, 0x08000000 and up).
#define SPLIT_PROJECTION_ID 0x04000000
// The matrix group ID of every other camera's projection, the camera's index added (camera_view_projection), past the
// split pieces' IDs, so that a camera's split piece and its whole view are never paired.
#define CAMERA_PROJECTION_ID (SPLIT_PROJECTION_ID + CAMERAS)
// The depth image every Mario Party draws its 3D with (Mario Party's gameman.c, Mario Party 2's and 3's
// func_8001BF90).
#define DEPTH_IMAGE 0x003D0800
// The cameras whose last viewport is kept, to tell a cut from a pan.
#define CAMERAS 16
// The pieces of a frame a camera's last viewport is kept for each, in the order it draws them (cut).
#define PIECES 4
// A viewport moved further than this between two frames, in its quarter pixels, is a cut.
#define CUT_X (64 * 4)
#define CUT_Y (48 * 4)

void guMtxL2F(float mf[4][4], Mtx* m);
void guMtxF2L(float mf[4][4], Mtx* m);
f32 mp_aspect_ratio(void);

static Mtx shifted_projections[SHIFTED];
static Vp centred_viewports[SHIFTED];
static s32 shifted_index;
static Vp last_viewports[CAMERAS][PIECES];
// How many of its pieces each camera has drawn this frame so far (cut).
static u8 pieces_drawn[CAMERAS];
// The last scissor while it closes the border, as gEXSetScissor takes it: its left and right edges' origins, and its
// edges (left, top, right, bottom) in pixels, the left and right from their origins.
static s32 wiping;
static u16 wipe_origins[2];
static s32 wipe_edges[4];
// Whether the scene's 3D is cut at the border's bottom edge (camera_view_border_bottom).
static s32 border_bottom;
// Which right half of a split screen draws no triangle in its pass (camera_view_split_right_bare): SPLIT_BARE_MIDDLE,
// SPLIT_BARE_SLIDING or none.
static s32 split_right_bare;
// How far toward the window's sides RT64 draws an origin, under the HUD placement (camera_view_hud_share), below 0 while
// no game's patch has said.
static f32 split_hud_share = -1.0f;
// How much the scene's cameras' viewports are zoomed by the game's patch, and the line they are zoomed about, in quarter
// pixels (camera_view_zoom).
static f32 view_zoom = 1.0f;
static s32 view_zoom_centre = SCREEN_H * 2;
// Whether the next camera's projection is a new shot, not drawn between the frame before's and its own (camera_view_cut).
static s32 cut_next;
// Whether the last camera's scissor is a sideways wipe's, with a triangle of no area under the open border, and that
// border as span_width takes it.
static s32 spanning;
static u16 span_origins[2];
static s32 span_edges[2];
// Whether the last camera's scissor is a widened camera's, whose 3D RT64 may draw only past 4:3
// (camera_view_span_after).
static s32 marking;
// The camera of the latest projection set (camera_view_projection), the camera of the frame's latest piece of a split
// screen (camera_view_split_scissor), and the frame before's (camera_view_frame_end); -1 for none.
static s32 projection_camera = -1;
static s32 split_camera = -1;
static s32 split_camera_before = -1;
// The triangle of no area under a sideways wipe's open border: its one corner in front of the camera, on the identity.
static Mtx identity = { { { 0x00010000, 0, 0x00000001, 0 }, { 0, 0x00010000, 0, 0x00000001 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } } };
static Vtx in_front = { { { 0, 0, -1 }, 0, { 0, 0 }, { 0, 0, 0, 0 } } };
// Where a triangle of no area is put on the screen (gSPModifyVertex's G_MWO_POINT_XYSCREEN, in quarter pixels): a
// quarter pixel right of and below the screen's middle. RT64 draws a task's 3D only where its triangles, each cut to the
// screen's 4:3 and the scissor, cover some of it, and a triangle of no area on a whole pixel, as the screen's middle
// is, covers none (camera_view_span_after).
#define MARK_X (SCREEN_W / 2 * 4 + 1)
#define MARK_Y (SCREEN_H / 2 * 4 + 1)
// The triangle of no area under a split screen's whole screen (split_whole): its one corner at the screen's middle,
// on the identity for its projection as for its model.
static Vtx at_middle = { { { 0, 0, 0 }, 0, { 0, 0 }, { 0, 0, 0, 0 } } };

// Whether the viewport moved or zoomed further than a pan does since the camera's last frame: since the same piece's,
// the camera's how-manyth projection of the frame it is. Mario Party 3's Picking Panic draws its screen's top and
// bottom halves with one camera, and to the camera's last viewport alone each half's was the other's moved half the
// screen, a cut every frame: as its intro zooms out from the tree, the halves' scenes were drawn at the game frame's
// zoom in the first frame between the game's and held in the other three (n64hub/mario-party-3-recomp#387).
static s32 cut(s32 camera, Vp* viewport) {
    Vp* last;
    s32 dx, dy, scale, last_scale, jumped, piece;

    if ((camera < 0) || (camera >= CAMERAS)) {
        return FALSE;
    }
    piece = pieces_drawn[camera];
    if (piece < PIECES - 1) {
        pieces_drawn[camera]++;
    }
    last = &last_viewports[camera][piece];
    dx = viewport->vp.vtrans[0] - last->vp.vtrans[0];
    dy = viewport->vp.vtrans[1] - last->vp.vtrans[1];
    scale = viewport->vp.vscale[0];
    last_scale = last->vp.vscale[0];
    jumped = (dx > CUT_X) || (-dx > CUT_X) || (dy > CUT_Y) || (-dy > CUT_Y) || (scale * 4 > last_scale * 5) ||
             (last_scale * 4 > scale * 5);
    *last = *viewport;
    return jumped;
}

// Whether an edge is on a sideways wipe's steps across the border.
static s32 wipe_step(s32 x) {
    return (x >= BORDER_LEFT) && (x <= BORDER_RIGHT) && (((x - BORDER_LEFT) % WIPE_STEP) == 0);
}

// Whether the scissor is the border, or the border in a sideways wipe: one edge at the border's, the other on its steps.
static s32 border_wipe(s32 left, s32 right) {
    return wipe_step(left) && wipe_step(right) && (left <= right) && ((left == BORDER_LEFT) || (right == BORDER_RIGHT));
}

// An edge across the border as the origin as far across the window.
static u16 border_origin(s32 x) {
    return (u16)(((x - BORDER_LEFT) * G_EX_ORIGIN_RIGHT) / (BORDER_RIGHT - BORDER_LEFT));
}

s32 camera_view_widened(s32 left, s32 right) {
    return ((left == 0) && ((right == SCREEN_W) || (right == SCREEN_LAST))) || border_wipe(left, right);
}

void camera_view_border_bottom(s32 kept) {
    border_bottom = kept;
}

void camera_view_split_right_bare(s32 bare) {
    split_right_bare = bare;
}

void camera_view_hud_share(f32 share) {
    split_hud_share = share;
}

void camera_view_zoom(f32 zoom, s32 centre_y) {
    view_zoom = (zoom > 1.0f) ? zoom : 1.0f;
    view_zoom_centre = centre_y;
}

void camera_view_cut(void) {
    cut_next = TRUE;
}

s32 camera_view_wipe(u16 origins[2], s32 edges[4]) {
    s32 i, was = wiping;

    wiping = FALSE;
    for (i = 0; i < 2; i++) {
        origins[i] = wipe_origins[i];
    }
    for (i = 0; i < 4; i++) {
        edges[i] = wipe_edges[i];
    }
    return was;
}

// The scissor as camera_view_wipe gives it, if it closes the border: inside it and short of it on a side, sideways or
// to a band.
static void keep_wipe(s32 left, s32 top, s32 right, s32 bottom, u16 left_origin, s32 left_x, u16 right_origin,
                      s32 right_x, s32 wipe_top, s32 wipe_bottom) {
    wiping = (left >= BORDER_LEFT) && (top >= BORDER_TOP) && (right <= BORDER_RIGHT) && (bottom <= BORDER_BOTTOM) &&
             ((left > BORDER_LEFT) || (top > BORDER_TOP) || (right < BORDER_RIGHT) || (bottom < BORDER_BOTTOM));
    wipe_origins[0] = left_origin;
    wipe_origins[1] = right_origin;
    wipe_edges[0] = left_x;
    wipe_edges[1] = wipe_top;
    wipe_edges[2] = right_x;
    wipe_edges[3] = wipe_bottom;
}

// A triangle of no area, which draws nothing, at a point RT64 counts as drawn (MARK_X, MARK_Y), under the camera's
// projection and the scissor set. The modes it changes are put back after it.
static void no_area(Gfx** gfx) {
    gDPPipeSync((*gfx)++);
    gEXPushOtherMode((*gfx)++);
    gEXPushGeometryMode((*gfx)++);
    gDPSetCycleType((*gfx)++, G_CYC_1CYCLE);
    gSPClearGeometryMode((*gfx)++, G_CULL_BOTH);
    gEXMatrixGroupNoInterpolate((*gfx)++, G_EX_PUSH, G_MTX_MODELVIEW, G_EX_EDIT_NONE);
    gSPMatrix((*gfx)++, &identity, G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_PUSH);
    gSPVertex((*gfx)++, &in_front, 1, 0);
    gSPModifyVertex((*gfx)++, 0, G_MWO_POINT_XYSCREEN, (MARK_X << 16) | MARK_Y);
    gSP1Triangle((*gfx)++, 0, 0, 0, 0);
    gSPPopMatrix((*gfx)++, G_MTX_MODELVIEW);
    gEXPopMatrixGroup((*gfx)++, G_MTX_MODELVIEW);
    gDPPipeSync((*gfx)++);
    gEXPopGeometryMode((*gfx)++);
    gEXPopOtherMode((*gfx)++);
}

// A triangle of no area under the scissor the border has open (its left and right edges' origins and offsets), so that
// the scissors of the projection it is drawn under span the frame's width. The scissor is put back after it.
static void span_width(Gfx** gfx, u16 left_origin, s32 left_x, u16 right_origin, s32 right_x) {
    spanning = TRUE;
    span_origins[0] = left_origin;
    span_origins[1] = right_origin;
    span_edges[0] = left_x;
    span_edges[1] = right_x;
    gEXPushScissor((*gfx)++);
    gEXSetScissor((*gfx)++, G_SC_NON_INTERLACE, left_origin, right_origin, left_x, 0, right_x, SCREEN_H);
    no_area(gfx);
    gEXPopScissor((*gfx)++);
}

// A triangle of no area under the whole screen's scissor, which draws nothing, so that the pass it is drawn in is the
// screen's width, under a projection of its own. The scissor and the projection are put back after it. The projection
// stays in the matrix group of the camera's set before it: RT64 never takes a projection's group off again
// (gEXPopMatrixGroup puts its proj bit where RT64 doesn't read it, and keeps only G_MTX_PROJECTION's bit 0 there, where
// F3DEX2's is 0x04), so a group of no ID pushed here for the triangle stayed, and the half's camera, whose projection
// Mario Party 3 sets before its scissor, was drawn in it: RT64 pairs a projection of no ID with nothing, and Thwomp
// Pull's halves, zoomed and cut as a widened split screen's, were drawn in no frame between the game's as they are
// between, the cameras' pans stepping and each half's ropes in pieces (n64hub/mario-party-3-recomp#476). The triangle
// pairs with its own, which draws nothing, in the frame before.
static void split_whole(Gfx** gfx) {
    gEXEnable((*gfx)++);
    gEXPushScissor((*gfx)++);
    gDPSetScissor((*gfx)++, G_SC_NON_INTERLACE, 0, 0, SCREEN_W, SCREEN_H);
    gDPPipeSync((*gfx)++);
    gEXPushOtherMode((*gfx)++);
    gEXPushGeometryMode((*gfx)++);
    gDPSetCycleType((*gfx)++, G_CYC_1CYCLE);
    gSPClearGeometryMode((*gfx)++, G_CULL_BOTH);
    gEXPushProjectionMatrix((*gfx)++);
    gSPMatrix((*gfx)++, &identity, G_MTX_PROJECTION | G_MTX_LOAD | G_MTX_NOPUSH);
    gEXMatrixGroupNoInterpolate((*gfx)++, G_EX_PUSH, G_MTX_MODELVIEW, G_EX_EDIT_NONE);
    gSPMatrix((*gfx)++, &identity, G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_PUSH);
    gSPVertex((*gfx)++, &at_middle, 1, 0);
    gSP1Triangle((*gfx)++, 0, 0, 0, 0);
    gSPPopMatrix((*gfx)++, G_MTX_MODELVIEW);
    gEXPopMatrixGroup((*gfx)++, G_MTX_MODELVIEW);
    gEXPopProjectionMatrix((*gfx)++);
    gDPPipeSync((*gfx)++);
    gEXPopGeometryMode((*gfx)++);
    gEXPopOtherMode((*gfx)++);
    gEXPopScissor((*gfx)++);
}

// The pass RT64 draws in ended, and a new one started at the next thing drawn: RT64 starts one where the depth image
// changes, as it does where the game clears the depth buffer. The depth image, set away and back, is the same.
static void new_pass(Gfx** gfx) {
    gDPPipeSync((*gfx)++);
    gDPSetDepthImage((*gfx)++, 0);
    gDPSetDepthImage((*gfx)++, DEPTH_IMAGE);
}

// The whole screen's bottom edge, at 239 as some scenes give it.
static s32 bottom_edge(s32 bottom) {
    return (bottom == SCREEN_LAST_LINE) ? SCREEN_H : bottom;
}

static s32 right_edge(s32 right);
static s32 split_bare(s32 left, s32 right);
static s32 split_beside_bare(s32 left, s32 right);
static f32 split_times(void);
static s32 split_centre_x(s32 x, f32 times);

void camera_view_scissor(Gfx** gfx, s32 left, s32 top, s32 right, s32 bottom) {
    u16 left_origin = G_EX_ORIGIN_LEFT;
    u16 right_origin = G_EX_ORIGIN_RIGHT;
    f32 widest = board_back_widest();
    s32 game_top, game_bottom;
    s32 sideways = (left > BORDER_LEFT) || ((left != 0) && (right < BORDER_RIGHT));

    bottom = bottom_edge(bottom);
    game_top = top;
    game_bottom = bottom;
    spanning = FALSE;
    marking = FALSE;
    if (board_back_4x3() && (left == INSET_LEFT) && (top == INSET_TOP) && (right == INSET_RIGHT) &&
        (bottom == INSET_BOTTOM)) {
        left = 0;
        top = 0;
        right = SCREEN_W;
        bottom = SCREEN_H;
    }
    if (border_bottom && (bottom > BORDER_BOTTOM) && (top < BORDER_BOTTOM)) {
        bottom = BORDER_BOTTOM;
    }
    // A closed wipe draws nothing, as the game's own scissor does.
    if (camera_view_widened(left, right) && (left < right) && !board_back_4x3()) {
        if ((top == BORDER_TOP) && (bottom == BORDER_BOTTOM)) {
            top = 0;
            if (!border_bottom) {
                bottom = SCREEN_H;
            }
        }
        if (left != 0) {
            left_origin = border_origin(left);
            right_origin = border_origin(right);
        }
        marking = TRUE;
        gEXEnable((*gfx)++);
        if (widest > WIDEST_4X3) {
            // Each edge as far across the picture's width (SCREEN_H * widest) from its middle, the window's centre.
            f32 width = SCREEN_H * widest;
            s32 left_x = (s32)(width * ((f32)left_origin / G_EX_ORIGIN_RIGHT - 0.5f));
            s32 right_x = (s32)(width * ((f32)right_origin / G_EX_ORIGIN_RIGHT - 0.5f));
            if (sideways) {
                span_width(gfx, G_EX_ORIGIN_CENTER, (s32)(width * -0.5f), G_EX_ORIGIN_CENTER, (s32)(width * 0.5f));
            }
            gEXSetScissor((*gfx)++, G_SC_NON_INTERLACE, G_EX_ORIGIN_CENTER, G_EX_ORIGIN_CENTER, left_x, top, right_x,
                          bottom);
            keep_wipe(left, game_top, right, game_bottom, G_EX_ORIGIN_CENTER, left_x, G_EX_ORIGIN_CENTER, right_x, top,
                      bottom);
            return;
        }
        if (sideways) {
            span_width(gfx, G_EX_ORIGIN_LEFT, 0, G_EX_ORIGIN_RIGHT, 0);
        }
        gEXSetScissor((*gfx)++, G_SC_NON_INTERLACE, left_origin, right_origin, 0, top, 0, bottom);
        keep_wipe(left, game_top, right, game_bottom, left_origin, 0, right_origin, 0, top, bottom);
        return;
    }

    // A half or a quarter of a screen split between players: an edge on the screen's middle, in a scene drawn wider
    // than 4:3.
    if ((left < right) && ((left == SCREEN_W / 2) || (right == SCREEN_W / 2)) && !board_back_4x3()) {
        split_whole(gfx);
    }
    // The whole screen's camera of a 4:3 picture whose sides a zoomed map fills (board_back_sides_filled): its edges from
    // the window's centre, as far from it as from the screen's middle. A piece of a split screen there is widened as any
    // other's is (camera_view_split).
    if (board_back_sides_filled() && (left < right)) {
        s32 left_x = left - SCREEN_W / 2;
        s32 right_x = ((right > SCREEN_W) ? SCREEN_W : right) - SCREEN_W / 2;

        gEXEnable((*gfx)++);
        gEXSetScissor((*gfx)++, G_SC_NON_INTERLACE, G_EX_ORIGIN_CENTER, G_EX_ORIGIN_CENTER, left_x, top, right_x,
                      bottom);
        keep_wipe(left, top, right, bottom, G_EX_ORIGIN_CENTER, left_x, G_EX_ORIGIN_CENTER, right_x, top, bottom);
        return;
    }
    gDPSetScissor((*gfx)++, G_SC_NON_INTERLACE, left, top, right, bottom);
    keep_wipe(left, top, right, bottom, G_EX_ORIGIN_NONE, left, G_EX_ORIGIN_NONE, right, top, bottom);
}

// The whole screen's right edge, at 319 as some scenes give it.
static s32 right_edge(s32 right) {
    return (right == SCREEN_LAST) ? SCREEN_W : right;
}

// Whether the scene playing has its pieces drawn as a split screen's while the picture is held to 4:3
// (camera_view_split_4x3).
static s32 split_4x3;

void camera_view_split_4x3(s32 drawn) {
    split_4x3 = drawn;
}

// Whether a picture held to 4:3 has its pieces drawn as a split screen's at 4:3's own size, black at the window's sides.
static s32 split_held(void) {
    return split_4x3 && board_back_4x3() && !board_back_sides_filled();
}

// The right edge of a view past the screen's (324) as the screen's, in a 4:3 picture whose pieces are drawn as a split
// screen's: Mario Party's Tipsy Tourney gives its right-hand views either.
static s32 filled_right(s32 right) {
    return ((board_back_sides_filled() || split_held()) && (right > SCREEN_W)) ? SCREEN_W : right;
}

// A picture held to 4:3 keeps its pieces there, but one whose sides a zoomed map fills has them widened over the map,
// their shapes kept. Mario Party's Tipsy Tourney's four views were taken out to the window's sides by their scissor
// alone, each in a pass RT64 did not fit to 4:3, which it drew as wide as the window: the boxes and the players in them
// a third too wide at 16:9 (n64hub/mario-party-trinity-recomp#829). With its clouds kept to 4:3 its views, on the game's
// own scissors, were stretched the same, all but the first, and cut at 4:3's edges: its pieces are drawn as a split
// screen's there too, as wide as 4:3 (split_held).
s32 camera_view_split(s32 left, s32 right) {
    right = right_edge(filled_right(right));
    if ((left >= right) || (board_back_4x3() && !board_back_sides_filled() && !split_held())) {
        return FALSE;
    }
    // A piece at the screen's left or right side, the other edge inside it (as the pieces slide in from the whole
    // screen), or with an edge on the screen's middle.
    return ((left == 0) && (right < SCREEN_W)) || ((left > 0) && (right == SCREEN_W)) || (left == SCREEN_W / 2) ||
           (right == SCREEN_W / 2);
}

// How much wider than 4:3 a split screen's pieces are drawn, as a width over 4:3's: the window's, or a scene's widest
// where that is narrower (board_back_widest); 1 for a picture held to 4:3 (split_held).
static f32 split_times(void) {
    f32 widest = board_back_widest();
    f32 times = mp_aspect_ratio() / WIDEST_4X3;

    if (split_held()) {
        return 1.0f;
    }
    if ((widest > WIDEST_4X3) && (widest / WIDEST_4X3 < times)) {
        return widest / WIDEST_4X3;
    }
    return times;
}

f32 camera_view_split_x(f32 middle, f32 x) {
    return x + (middle - SCREEN_W / 2) * (split_times() - 1.0f);
}

// An edge of a split screen's piece as gEXSetScissor takes it: the origin as far across the window (its x from there
// 0) as the edge is from the window's centre, as far from the screen's middle as across the console's screen, times how
// much wider than 4:3 the pieces are drawn; at the screen's side, while they are as wide as the window, the window's
// edge. An x from an origin is drawn as wide as a 4:3 picture's pixels only in a pass RT64 fits to 4:3 (as wide for its
// height as the screen, with all it draws in it), and as the console's screen stretched to the window's in any other:
// in its pass of its own (new_pass), a half's scissor, 0.67 as wide as high, had its edge at the screen's middle stay
// there, and Handcar Havoc's, 16 short of it, which at 16:9 is 21 of a 4:3 picture's pixels short of the window's
// centre, stopped 28 short. An origin is the same in either, while the HUD placement is the window's (Expand, or 16:9
// in a 16:9 window); under a narrower one RT64 draws origins nearer the centre in a fitted pass, the window's sides'
// at the HUD's, so a piece in a fitted pass has its outer edges from the centre (split_centre_x), its others here,
// as has every edge of one in a pass that is not.
static u16 split_edge(s32 x, f32 times) {
    f32 across = 0.5f + (right_edge(x) - SCREEN_W / 2) * times / (SCREEN_H * mp_aspect_ratio());
    s32 origin = (s32)(across * G_EX_ORIGIN_RIGHT + 0.5f);

    return (u16)((origin < G_EX_ORIGIN_LEFT) ? G_EX_ORIGIN_LEFT :
                 (origin > G_EX_ORIGIN_RIGHT) ? G_EX_ORIGIN_RIGHT : origin);
}

// Whether a piece of a split screen is a half, from the screen's top to its bottom (or the border's), not a quarter.
static s32 split_half(s32 top, s32 bottom) {
    return (top <= BORDER_TOP) && (bottom >= BORDER_BOTTOM);
}

// Whether RT64 fits a split screen's piece's pass to 4:3: a half that draws the triangle in it (split_whole), or a piece
// as wide for its height as the screen, within the tenth RT64 allows, as a quarter (160 by 120) is. The HUD the game
// draws after its last piece, in that piece's pass, is the whole screen's width, and keeps the pass fitted, so the last
// half is fitted with or without the triangle: Mario Party 3's Fowl Play, its halves once drawn without it, had its
// right half's edges as origins in that fitted pass, and it stopped at the HUD's side under the HUD placement 16:9, a
// strip of the course past it drawn wrong (lit to x 2241 of 2560 at 2560x1080).
static s32 split_fitted_pass(s32 left, s32 top, s32 right, s32 bottom) {
    f32 ratio;

    if (split_half(top, bottom)) {
        return TRUE;
    }
    right = right_edge(right);
    ratio = (f32)(right - left) * SCREEN_H / ((f32)(bottom - top) * SCREEN_W);
    return (bottom > top) && (ratio > 0.9f) && (ratio < 1.1f);
}

// An outer edge of a split screen's piece in a pass RT64 fits to 4:3, as gEXSetScissor takes it, from the window's centre
// (G_EX_ORIGIN_CENTER): as far from the screen's middle as the edge is, times how much wider than 4:3 the pieces are
// drawn. RT64 draws an x in a fitted pass that much nearer the centre, so the edge lands as far across the window as it
// is across the screen, whatever the HUD placement; an origin's edge there is at the HUD's side (split_edge). A
// quarter's outer edges, with origins, stopped at 16:9's sides in a wider window under the HUD placement 16:9: Mario
// Party 3's Frigid Bridges at 2340x1234 had 72 pixels of black at each side. The left edge is truncated toward the
// middle, under a pixel inside the window's left side, where RT64's snap to the grid of whole pixels takes it, and not
// past it (a scissor left of the window's is no scissor to Vulkan); one a float's hair from a whole pixel is taken as on
// it, as 21:9's is, 160 by 1.7499999 (2.3333333 over 1.3333334): truncated, it was a pixel inside, and Mario Party 3's
// End of the Line at 1680x720 had a strip 3 pixels wide at the left view's side the 3D left alone. The snap takes a
// right edge from the centre down a pixel, so a right edge at the screen's side goes two past it, which the window cuts,
// or, where the scene is held narrower than the window (board_back_widest), the black beside it covers: it is drawn last
// in the frame, over the 3D (the engine's src/wipe.cpp, mp_wipe_picture_sides), from the next whole pixel. Mario Party
// 3's Thwomp Pull, held to 1.78 in a 17:9 window, truncated its right half's 213.3 to 213, drawn from 212.5, and the sky
// behind the 3D stood in a strip 14 pixels wide to the black at 4096x2160 (n64hub/mario-party-trinity-recomp#996).
static s32 split_centre_x(s32 x, f32 times) {
    f32 across = (right_edge(x) - SCREEN_W / 2) * times;
    s32 from = (s32)(across + ((across < 0.0f) ? -0.01f : 0.01f));

    if (right_edge(x) == SCREEN_W) {
        from += 2;
    }
    return from;
}

// The whole number at x or below it.
static s32 whole_below(f32 x) {
    s32 whole = (s32)x;

    return ((f32)whole > x) ? (whole - 1) : whole;
}

// An inner edge of a split screen's piece, in a pass it is taken as fitted to 4:3, as gEXSetScissor takes it (origin and
// x), placed where it lands as far across the window as the edge is across the screen, times how much wider than 4:3 the
// pieces are drawn, whether RT64 fits the pass or not; FALSE where the HUD placement is not known, or draws every origin
// at the window's centre. RT64 judges a pass fitted by the scissors it keeps, each cut to the console's screen, and an
// edge from the centre (split_centre_x) keeps it as far from the screen's middle as it is drawn from the window's: a
// piece as wide for its height as the screen, its edge 150 right of the middle, was kept 213 right of it, and RT64 fitted
// the pass only while that was within a tenth of the piece's shape. Mario Party 3's Aces High grows the winner's
// quarter to the whole screen, and at 2340x1234 under the HUD placement 16:9 the bottom left one's right edge, from the
// centre, ran up to 311 pixels past the black line beside it while it was 211 to 291 of the screen's 320 across, drawn
// stretched to the window's in a pass RT64 did not fit. An x from an origin is drawn at x itself in a pass RT64 fits,
// the origin as far across the window as RT64 places it under the HUD placement (as computeOrigin does, a whole pixel
// of the screen), and stretched to the window's with the origin in one it does not: an origin RT64 places on the edge's
// own pixel lands there in either with no x left over, and kept as far across the screen as the piece is, its pass is
// fitted as its shape is. Past the HUD's side the origin stops at the window's side and the x is the fitted pass's.
// RT64 then snaps the edge to the next of the console's pixels away from the centre (convertFixedRect), less than one
// out, so an x that is not whole is cut toward the centre: an origin merely near the edge with the x rounded to the
// nearest was up to half a pixel out already, and the snap put it a whole one or two from where it is wanted. As Aces
// High's winner's quarter grew, two game frames in 15 had the next quarter's edge past the black line that covers it, a
// strip of the clear colour a pixel wide at 1760x990 beside the line (n64hub/mario-party-trinity-recomp#1104).
static s32 split_inner_edge(s32 x, f32 times, u16* origin, s32* from) {
    f32 share = split_hud_share;
    f32 widening = mp_aspect_ratio() / WIDEST_4X3;
    f32 kept, placed, stored;
    s32 pixel, at;

    if (!(share > 0.0f) || !(widening > 1.0f)) {
        return FALSE;
    }
    kept = SCREEN_W / 2 + (right_edge(x) - SCREEN_W / 2) * times / widening;
    // The pixel of the screen's whose origin RT64 places on the edge's, and the origin it takes as that pixel.
    pixel = (s32)(SCREEN_W / 2 + ((s32)(kept + 0.5f) - SCREEN_W / 2) / share + 0.5f);
    pixel = (pixel < 0) ? 0 : (pixel > SCREEN_W) ? SCREEN_W : pixel;
    at = (pixel * G_EX_ORIGIN_RIGHT + SCREEN_W - 1) / SCREEN_W;
    placed = (f32)((s32)(pixel * share + (SCREEN_W / 2) * (1.0f - share) + 0.5f));
    // The origin's own x is counted in quarters of a pixel, and the edge's taken up to a whole one.
    stored = kept * widening - placed * (widening - 1.0f) - (f32)(((SCREEN_W * 4 * at) / G_EX_ORIGIN_RIGHT + 3) / 4);
    *origin = (u16)at;
    *from = whole_below(stored + ((at > G_EX_ORIGIN_CENTER) ? 0.01f : 0.99f));
    return TRUE;
}

// Whether a split screen's piece's edge is inside the screen and more than a pixel from its middle: an edge on the
// middle (or a pixel off it, as a quarter's) is at the window's centre whatever the HUD placement, and keeps its origin
// (camera_view_split_scissor).
static s32 split_inner_off_middle(s32 x) {
    x = right_edge(x);
    return (x > 0) && (x < SCREEN_W) && ((x < SCREEN_W / 2 - 1) || (x > SCREEN_W / 2 + 1));
}

void camera_view_split_scissor(Gfx** gfx, s32 left, s32 top, s32 right, s32 bottom) {
    f32 times;
    u16 left_origin, right_origin;
    s32 left_x = 0;
    s32 right_x = 0;
    s32 fitted;

    bottom = bottom_edge(bottom);
    if (!camera_view_split(left, right)) {
        camera_view_scissor(gfx, left, top, right, bottom);
        return;
    }
    right = filled_right(right);
    times = split_times();
    // A piece whose shape does not fit its pass is fitted after all where it is the frame's last, with the HUD the game
    // draws after it in its pass, the whole screen's width (split_fitted_pass), taken as the piece of the camera the
    // frame before drew last: a pass's fit is known only once the frame is drawn, and by then the list with the piece's
    // scissor in it has gone to the RSP, sent before the HUD's tasks. A camera's scissor is set more than once in a
    // frame (Mario Party 3 sets it in the list each of its models calls, then in the frame's), so the last piece is its
    // camera's and not the last scissor set. Mario Party 3's Aces High grows the winner's quarter to the whole screen,
    // the others shrinking to strips beside and under it, and at 32:9 under the HUD placement 16:9 the bottom right one,
    // 28 to 320 by 206 to 240 and drawn last, had its edges as origins, at the HUD's: its cloud floor ran from x 160 to
    // 427 of 569, the clear colour past it to the window's side.
    split_camera = projection_camera;
    fitted = split_fitted_pass(left, top, right, bottom) ||
             ((split_camera >= 0) && (split_camera == split_camera_before));
    // A half sliding in with no triangle (SPLIT_BARE_SLIDING), its left edge inside the screen's right half, is in a pass
    // RT64 does not fit, last or not, and keeps its origins: Mario Party 2's Dungeon Dash's right view, its left edge
    // from the centre, was drawn that much further right again, the clear colour between it and the chain (at 1600x900,
    // from x 1160 to 1280 with the left view's side at 1155).
    if (split_bare(left, right) && split_inner_off_middle(left)) {
        fitted = FALSE;
    }
    left_origin = split_edge(left, times);
    right_origin = split_edge(right, times);
    // An edge inside the screen keeps its origin, which a fitted pass draws only a fraction of a pixel nearer the centre
    // there, and which RT64 snaps away from the centre where one from the centre is snapped toward the left: a quarter's
    // edge a pixel right of the middle, from the centre, started the right quarters 5 pixels further left at 2340x1234,
    // the black line between the quarters 7 pixels wide in place of 12.
    if (fitted && (left == 0)) {
        left_origin = G_EX_ORIGIN_CENTER;
        left_x = split_centre_x(left, times);
    }
    if (fitted && (right_edge(right) == SCREEN_W)) {
        right_origin = G_EX_ORIGIN_CENTER;
        right_x = split_centre_x(right, times);
    }
    // An inner edge away from the screen's middle, in a fitted pass, from the centre too: an origin there is drawn at
    // the HUD's width, which under a HUD placement narrower than the window is nearer the centre than the window's.
    // Mario Party 3's Aces High grows the winner's quarter to the whole screen, its inner edges sliding to the far
    // side; at 32:9 under the HUD placement 16:9, Luigi's quarter, 42 to 320 by 0 to 206 and so fitted, started at
    // x 181 of 569 in place of 75, plain sky between it and the quarter beside it.
    // Where the HUD placement is known, one that lands there whether RT64 fits the pass or not (split_inner_edge).
    if (fitted && split_inner_off_middle(left) && !split_inner_edge(left, times, &left_origin, &left_x)) {
        left_origin = G_EX_ORIGIN_CENTER;
        left_x = split_centre_x(left, times);
    }
    // The left half beside a right half sliding in with no triangle keeps its inner edge's origin, as that half's left
    // edge is one (in its pass, not fitted), so the two meet: Mario Party 2's Dungeon Dash, the left view's edge from the
    // centre, truncated to 4:3's pixels, and the right view's an origin, had 3 to 7 pixels of the clear colour between
    // them at 1600x900 as the chain slid in.
    if (fitted && split_inner_off_middle(right) && !split_beside_bare(left, right) &&
        !split_inner_edge(right, times, &right_origin, &right_x)) {
        right_origin = G_EX_ORIGIN_CENTER;
        right_x = split_centre_x(right, times);
    }
    spanning = FALSE;
    marking = FALSE;
    new_pass(gfx);
    if (split_half(top, bottom) && !split_bare(left, right)) {
        split_whole(gfx);
    }
    gEXEnable((*gfx)++);
    gEXSetScissor((*gfx)++, G_SC_NON_INTERLACE, left_origin, right_origin, left_x, top, right_x, bottom);
    keep_wipe(left, top, right, bottom, left_origin, left_x, right_origin, right_x, top, bottom);
}

// Whether a half of a split screen draws no triangle in its pass (camera_view_split_right_bare): one from the screen's
// middle (or a pixel right of it), or, sliding, one from inside the screen's right half to its right side.
static s32 split_bare(s32 left, s32 right) {
    if ((split_right_bare != SPLIT_BARE_MIDDLE) && (split_right_bare != SPLIT_BARE_SLIDING)) {
        return FALSE;
    }
    if ((left >= SCREEN_W / 2) && (left <= SCREEN_W / 2 + 1)) {
        return TRUE;
    }
    return (split_right_bare == SPLIT_BARE_SLIDING) && (left > SCREEN_W / 2) && (right_edge(right) == SCREEN_W);
}

// Whether a piece is the left half beside a right half sliding in with no triangle (SPLIT_BARE_SLIDING): from the
// screen's left side to inside its right half.
static s32 split_beside_bare(s32 left, s32 right) {
    return (split_right_bare == SPLIT_BARE_SLIDING) && (left == 0) && (right_edge(right) > SCREEN_W / 2 + 1) &&
           (right_edge(right) < SCREEN_W);
}

void camera_view_frame_end(void) {
    s32 i;

    split_camera_before = split_camera;
    split_camera = -1;
    for (i = 0; i < CAMERAS; i++) {
        pieces_drawn[i] = 0;
    }
}

// The game's picture (list) drawn with its x moved by x pixels, from the window's centre (camera_view_split_picture,
// camera_view.h).
static void split_picture_at(Gfx** gfx, Gfx* list, f32 x) {
    f32 quarters = (x - SCREEN_W / 2) * 4.0f;
    s32 offset = (s32)(quarters + ((quarters < 0.0f) ? -0.5f : 0.5f));

    gEXSetRectAlign((*gfx)++, G_EX_ORIGIN_CENTER, G_EX_ORIGIN_CENTER, offset, 0, offset, 0);
    gSPDisplayList((*gfx)++, list);
}

// The scissor for a part of it from left to right, in pixels from the window's centre, cut to its half of the window
// (side, -1 the left one), reach pixels wide, and to whole pixels, outwards.
static void split_picture_scissor(Gfx** gfx, s32 side, s32 reach, f32 left, f32 right) {
    s32 low = (side < 0) ? -reach : 0;
    s32 high = (side < 0) ? 0 : reach;
    s32 from = (s32)(left + SCREEN_W * 4) - SCREEN_W * 4;
    s32 to = (s32)(right + SCREEN_W * 4 + 0.999f) - SCREEN_W * 4;

    from = (from < low) ? low : ((from > high) ? high : from);
    to = (to < low) ? low : ((to > high) ? high : to);
    gEXSetScissor((*gfx)++, G_SC_NON_INTERLACE, G_EX_ORIGIN_CENTER, G_EX_ORIGIN_CENTER, from, 0, to, SCREEN_H);
}

void camera_view_split_picture(Gfx** gfx, Gfx* start, s32 band) {
    Gfx* list = *gfx;
    s32 count = *gfx - start;
    f32 out;
    f32 from, middle;
    s32 reach, side, i, times, step;

    if ((count <= 0) || (band <= 0) || board_back_4x3() || (mp_aspect_ratio() <= WIDEST_4X3 + 0.01f)) {
        return;
    }
    // How far each half's pieces' middles move out: half the pieces' width from the window's centre past 4:3's.
    out = (SCREEN_W / 2 * split_times() - SCREEN_W / 2) / 2.0f;
    if (out < 0.25f) {
        return;
    }
    reach = (s32)(SCREEN_W / 2 + 2.0f * out + 0.999f) + 2;
    for (i = 0; i < count; i++) {
        list[i] = start[i];
    }
    gSPEndDisplayList(&list[count]);
    *gfx = start;
    gSPBranchList((*gfx)++, &list[count + 1]);
    *gfx = &list[count + 1];
    gEXEnable((*gfx)++);
    gEXPushScissor((*gfx)++);
    for (side = -1; side <= 1; side += 2) {
        // The band on each side of the half, outwards from the half's two edges: half of the first is under the half.
        for (times = 0; (times * band - band / 2) < out; times++) {
            for (step = -1; step <= 1; step += 2) {
                // The half's edge this one is past, and the band's middle, in pixels from the window's centre.
                from = side * out + ((side == step) ? side * (SCREEN_W / 2) : 0);
                middle = from + step * times * band;
                split_picture_scissor(gfx, side, reach, middle - band / 2.0f, middle + band / 2.0f);
                split_picture_at(gfx, list, middle);
            }
        }
        split_picture_scissor(gfx, side, reach, side * out + ((side < 0) ? -(SCREEN_W / 2) : 0),
                              side * out + ((side < 0) ? 0 : (SCREEN_W / 2)));
        split_picture_at(gfx, list, side * out);
    }
    gEXSetRectAlign((*gfx)++, G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, 0, 0, 0, 0);
    gEXPopScissor((*gfx)++);
}

void camera_view_span(Gfx** gfx) {
    if (spanning) {
        span_width(gfx, span_origins[0], span_edges[0], span_origins[1], span_edges[1]);
    }
}

void camera_view_span_after(Gfx** gfx, Gfx* list) {
    if (spanning || marking) {
        gSPDisplayList((*gfx)++, list);
        if (spanning) {
            camera_view_span(gfx);
        } else {
            no_area(gfx);
        }
        gSPEndDisplayList((*gfx)++);
    }
}

void camera_view_projection(Gfx** gfx, s32 camera, Vp* viewport, u16 persp_norm, Mtx* projection, s32 widened) {
    u8 aspect = G_EX_ASPECT_AUTO;
    u8 interpolate = G_EX_COMPONENT_AUTO;
    u16 origin = G_EX_ORIGIN_NONE;
    u32 id = G_EX_ID_AUTO;
    u8 mode = G_EX_INTERPOLATE_SIMPLE;
    // The whole screen's viewport, in quarter pixels: the 4:3 screen's, or that of the screen zoomed as the game's patch
    // zooms its cameras' (camera_view_zoom), its scale and its middle's y, truncated as the patch truncates its own.
    s32 zoomed = (view_zoom > 1.0f);
    s32 whole_w = zoomed ? (s32)(SCREEN_W * 2 * view_zoom) : SCREEN_W * 2;
    s32 whole_h = zoomed ? (s32)(SCREEN_H * 2 * view_zoom) : SCREEN_H * 2;
    s32 whole_y = zoomed ? (s32)(view_zoom_centre + (SCREEN_H * 2 - view_zoom_centre) * view_zoom) : SCREEN_H * 2;

    // Every camera's projection in a group of its own camera's (CAMERA_PROJECTION_ID), interpolated as RT64 does one of
    // no ID (simply, each component as it is), so that it is paired with its own of the frame before alone. With no ID,
    // RT64 paired each scene with whichever of the frame before's differed least, and in a frame where the game drew
    // one camera and not another, it could draw the one halfway to the other's: in Mario Party's Mario's Rainbow Castle,
    // as the camera leaves the host's box for the castle's tower, a frame between the game's drew Toad, the host in the
    // screen's corner, halfway to the board camera's projection, several times his size in the screen's middle.
    projection_camera = ((camera >= 0) && (camera < CAMERAS)) ? camera : -1;
    if ((camera >= 0) && (camera < CAMERAS)) {
        id = CAMERA_PROJECTION_ID + (u32)camera;
        interpolate = G_EX_COMPONENT_INTERPOLATE;
    }

    // A piece of a split screen on a viewport from the window's centre (G_EX_ORIGIN_CENTER), which RT64 draws at the
    // window's scale without narrowing it to 4:3, SPLIT_VIEW quarter pixels to each side, past any window's edges. Its
    // projection draws on it what the piece's viewport drew, with the piece's middle as far from the window's centre as
    // from the screen's middle times how much wider than 4:3 the pieces are drawn, and its x from there as the piece drew
    // it, so that what the piece shows is widened with it: x = SPLIT_VIEW * x' / w from the centre where the piece drew
    // vtrans + vscale * x / w (in quarter pixels), y = 480 - 480 * y' / w where it drew vtrans - vscale * y / w.
    if ((widened == CAMERA_VIEW_SPLIT) && (viewport->vp.vscale[0] != 0) && (viewport->vp.vscale[1] != 0)) {
        Vp* whole = &centred_viewports[shifted_index];
        Mtx* moved = &shifted_projections[shifted_index];
        f32 times = split_times();
        f32 sx = (f32)viewport->vp.vscale[0] / SPLIT_VIEW;
        f32 dx = (f32)(viewport->vp.vtrans[0] - SCREEN_W * 2) * times / SPLIT_VIEW;
        f32 sy = (f32)viewport->vp.vscale[1] / (SCREEN_H * 2);
        f32 dy = (f32)(SCREEN_H * 2 - viewport->vp.vtrans[1]) / (SCREEN_H * 2);
        f32 m[4][4];
        s32 i;

        shifted_index = (shifted_index + 1) % SHIFTED;
        // Each piece's projection in a group of its own camera's (SPLIT_PROJECTION_ID), interpolated as RT64 does one of
        // no ID (simply, each component as it is), so that it is paired with its own of the frame before alone. With no
        // ID, RT64 paired each piece's scene with whichever of the frame before's cameras differed least, and in Mario
        // Party 3's Frigid Bridges, where the four quarters look at one world, a frame between the game's drew Luigi's
        // quarter halfway to another quarter's camera and its place on the screen: the course's start seen from lower
        // down, with black over the quarter's top quarter.
        id = SPLIT_PROJECTION_ID + (u32)camera;
        interpolate = G_EX_COMPONENT_INTERPOLATE;
        if (cut(camera, viewport)) {
            interpolate = G_EX_COMPONENT_SKIP;
        }
        *whole = *viewport;
        whole->vp.vscale[0] = SPLIT_VIEW;
        whole->vp.vscale[1] = SCREEN_H * 2;
        whole->vp.vtrans[0] = 0;
        whole->vp.vtrans[1] = SCREEN_H * 2;
        guMtxL2F(m, projection);
        for (i = 0; i < 4; i++) {
            m[i][0] = m[i][0] * sx + dx * m[i][3];
            m[i][1] = m[i][1] * sy + dy * m[i][3];
        }
        guMtxF2L(m, moved);
        viewport = whole;
        projection = moved;
        origin = G_EX_ORIGIN_CENTER;
        aspect = G_EX_ASPECT_STRETCH;
    }
    // The whole screen's viewport, and the camera's own in the projection: (x, y) at the viewport's middle plus its
    // scale times the projection's (x, y) / w, the y down, as the piece of a 4:3 scene below. Its scale was left in the
    // viewport, which RT64 doesn't interpolate, and a camera whose viewport grew stepped: Mario Party 3's Thwomp Pull
    // zooms in on its winners by growing their piece's viewport past the screen's sides (n64hub/mario-party-3-recomp#387).
    // On a viewport the screen's size it is as it was. In a scene the game's patch zooms (camera_view_zoom) the whole
    // screen is the zoomed one's, as for a piece of it below, so that a piece grown to the whole screen goes on from its
    // projection of the frame before: on the 4:3 screen's, the zoom went from the viewport into the projection in that
    // frame, and RT64, drawing the frame between from the one to the other, had the zoom's half or quarter of the way
    // alone. As the winner's quarter filled a 1.9:1 window in Mario Party 3's Awful Tower, zoomed 1.33 times, the winner
    // and the cloud under them were drawn 0.87 times as wide and high for one frame at 60 a second, 0.81 at 120
    // (n64hub/mario-party-trinity-recomp#833).
    else if (widened && (viewport->vp.vscale[0] != 0) && (viewport->vp.vscale[1] != 0)) {
        Vp* centred = &centred_viewports[shifted_index];
        Mtx* shifted = &shifted_projections[shifted_index];
        f32 sx = (f32)viewport->vp.vscale[0] / whole_w;
        f32 dx = (f32)(viewport->vp.vtrans[0] - SCREEN_W * 2) / whole_w;
        f32 sy = (f32)viewport->vp.vscale[1] / whole_h;
        f32 dy = (f32)(whole_y - viewport->vp.vtrans[1]) / whole_h;
        f32 m[4][4];
        s32 i;

        shifted_index = (shifted_index + 1) % SHIFTED;
        if (cut(camera, viewport)) {
            interpolate = G_EX_COMPONENT_SKIP;
        }
        *centred = *viewport;
        centred->vp.vscale[0] = whole_w;
        centred->vp.vscale[1] = whole_h;
        centred->vp.vtrans[0] = SCREEN_W * 2;
        centred->vp.vtrans[1] = whole_y;
        guMtxL2F(m, projection);
        for (i = 0; i < 4; i++) {
            m[i][0] = m[i][0] * sx + dx * m[i][3];
            m[i][1] = m[i][1] * sy + dy * m[i][3];
        }
        guMtxF2L(m, shifted);
        viewport = centred;
        projection = shifted;
        aspect = G_EX_ASPECT_ADJUST;
    }
    // A camera of a scene drawn at 4:3 (board_back_4x3, or a picture no wider) on a viewport short of the whole screen,
    // a piece of a split screen held to 4:3, on the whole screen's viewport, and its own viewport in its projection:
    // x = 640 + 640 * x' / w where it drew vtrans + vscale * x / w (in quarter pixels), y = 480 - 480 * y' / w where it
    // drew vtrans - vscale * y / w. RT64 interpolates a projection between the game's frames but not a viewport, and
    // drew the piece's scene where its viewport was in the game frame after the frames between it and the one before,
    // and the matrices between: as a piece slid or grew across the screen, its scene jumped all the way in the first
    // frame between the game's and stood still in the other three, against the piece's edges, its divider and the HUD
    // on it, which slide. Mario Party 3's Thwomp Pull slides the winners' piece over the screen at its end
    // (n64hub/mario-party-3-recomp#387): a still tree in it moved 8 or 9 of a 1280x720 window's pixels in the first
    // frame of the four and none in the other three; now about 1 in each. A viewport across the whole screen (each
    // half of a screen split across) keeps its aspect to RT64 (G_EX_ASPECT_AUTO) as before, which adjusts a
    // projection's x for a viewport and scissor as wide as the screen: that is still so. One narrower, which it didn't
    // adjust, is drawn at the aspect its projection has (G_EX_ASPECT_STRETCH). One across the screen but wider than it
    // is in the projection in x too: the zoom that follows the slide grows the winners' piece past the screen's sides,
    // and its x, left in the viewport, stepped 3 to 5 of a 640x360 picture's pixels in the first frame of the four and
    // none in the other three while its y slid. A viewport that jumped (cut) is a new shot, not interpolated.
    //
    // A scene whose cameras' viewports the game's patch zooms (camera_view_zoom) likewise, on the zoomed screen's
    // viewport, which is the whole screen's as RT64 sees it: Thwomp Pull, zoomed to fill a wide window, left its halves'
    // viewports to RT64 again, and its winners' piece, sliding over the screen and growing at the end, stepped as before
    // (n64hub/mario-party-3-recomp#476).
    else if (!widened && (board_back_4x3() || (mp_aspect_ratio() <= WIDEST_4X3 + 0.01f) || (view_zoom > 1.0f)) &&
             (viewport->vp.vscale[0] > 0) && (viewport->vp.vscale[1] > 0) &&
             ((viewport->vp.vscale[0] != whole_w) || (viewport->vp.vtrans[0] != SCREEN_W * 2) ||
              (viewport->vp.vscale[1] != whole_h) || (viewport->vp.vtrans[1] != whole_y))) {
        Vp* whole = &centred_viewports[shifted_index];
        Mtx* moved = &shifted_projections[shifted_index];
        s32 across = (viewport->vp.vtrans[0] - viewport->vp.vscale[0] <= 0) &&
                     (viewport->vp.vtrans[0] + viewport->vp.vscale[0] >= SCREEN_W * 4);
        f32 sx = (f32)viewport->vp.vscale[0] / whole_w;
        f32 dx = (f32)(viewport->vp.vtrans[0] - SCREEN_W * 2) / whole_w;
        f32 sy = (f32)viewport->vp.vscale[1] / whole_h;
        f32 dy = (f32)(whole_y - viewport->vp.vtrans[1]) / whole_h;
        f32 m[4][4];
        s32 i;

        shifted_index = (shifted_index + 1) % SHIFTED;
        if (cut(camera, viewport)) {
            interpolate = G_EX_COMPONENT_SKIP;
        }
        *whole = *viewport;
        whole->vp.vscale[0] = whole_w;
        whole->vp.vtrans[0] = SCREEN_W * 2;
        if (!across) {
            aspect = G_EX_ASPECT_STRETCH;
        }
        whole->vp.vscale[1] = whole_h;
        whole->vp.vtrans[1] = whole_y;
        guMtxL2F(m, projection);
        for (i = 0; i < 4; i++) {
            m[i][0] = m[i][0] * sx + dx * m[i][3];
            m[i][1] = m[i][1] * sy + dy * m[i][3];
        }
        guMtxF2L(m, moved);
        viewport = whole;
        projection = moved;
    }

    // A camera whose piece the game's patch draws another way from the frame before's (camera_view_cut) is a new shot: its
    // projection then is on another footing than the one before, and RT64, going from one to the other, drew the frame
    // between them on neither. Thwomp Pull's winning half, as it leaves the zoomed split screen to slide over the screen,
    // was drawn in that frame an eighth smaller than in the game's on both sides of it (n64hub/mario-party-3-recomp#476).
    if (cut_next) {
        interpolate = G_EX_COMPONENT_SKIP;
        cut_next = FALSE;
    }
    gEXEnable((*gfx)++);
    if (origin != G_EX_ORIGIN_NONE) {
        gEXViewport((*gfx)++, origin, viewport);
    }
    else {
        gSPViewport((*gfx)++, viewport);
    }
    gSPPerspNormalize((*gfx)++, persp_norm);
    gEXMatrixGroup((*gfx)++, id, mode, G_EX_NOPUSH, G_MTX_PROJECTION, interpolate,
                   interpolate, interpolate, interpolate, interpolate, G_EX_COMPONENT_SKIP, G_EX_COMPONENT_AUTO,
                   G_EX_ORDER_AUTO, G_EX_EDIT_NONE, aspect, G_EX_COMPONENT_SKIP, G_EX_COMPONENT_AUTO);
    gSPMatrix((*gfx)++, osVirtualToPhysical(projection), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);
}
