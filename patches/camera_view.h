#ifndef CAMERA_VIEW_H
#define CAMERA_VIEW_H

// A camera's view past 4:3 (camera_view.c says how). A game's patches of the two functions that start a camera's view
// in a display list, its scissor and its viewport and projection, call these in their place.

// Whether a camera with this scissor is drawn to the window's edges: the whole screen (to 320 or 319), or the console's
// overscan border (in a sideways wipe across it, too).
s32 camera_view_widened(s32 left, s32 right);
// Whether the scene playing has its cameras' 3D cut at the console's overscan border's bottom edge, whatever their
// scissors, the rest of it still out to the window's top and sides: for a scene whose 3D in the screen's bottom lines
// shows what a TV's overscan hid. A game's patch sets it as each scene starts.
void camera_view_border_bottom(s32 kept);
// The camera's scissor, to the window's edges for a widened camera.
void camera_view_scissor(Gfx** gfx, s32 left, s32 top, s32 right, s32 bottom);
// Whether the last camera's scissor closes the console's overscan border, as a wipe does (sideways, or to a band), and
// that scissor as gEXSetScissor takes it: its left and right edges' origins, and its edges (left, top, right, bottom)
// in pixels, the left and right from their origins. Forgotten once asked, so a scene whose camera doesn't come here
// never sees a wipe that ended in another.
s32 camera_view_wipe(u16 origins[2], s32 edges[4]);
// Where the last camera's scissor is a sideways wipe's, the triangle of no area that keeps its 3D on the window's
// viewport, again: after a list that set a projection or viewport of its own and put the camera's back, or set the clip
// ratio, which RT64 counts as a new projection. The scissor is put back after it.
void camera_view_span(Gfx** gfx);
// Where the last camera's scissor is a sideways wipe's, a list of the game's own that sets what RT64 counts as a new
// projection (the clip ratio), the triangle again after it, and the display list's end: for a game whose code ends the
// camera's list with a call of that list after the scissor, which follows these and is never read. Where it is any
// other widened camera's, the list, a triangle of no area by the screen's middle, so that a task that calls the
// camera's list and draws its 3D only past 4:3 is still drawn, and the end.
void camera_view_span_after(Gfx** gfx, Gfx* list);
// The camera's viewport, perspective normalization and projection, as the game sets them, with a widened camera's
// viewport kept in the middle. The modelview is the game's own, after this. camera is the game's index of the camera.
// widened is CAMERA_VIEW_SPLIT for a piece of a split screen widened with camera_view_split_scissor.
void camera_view_projection(Gfx** gfx, s32 camera, Vp* viewport, u16 persp_norm, Mtx* projection, s32 widened);
// How much the scene playing has its cameras' viewports zoomed past 4:3 by the game's patch (1 for not), and the line
// of the 4:3 screen they are zoomed about, in quarter pixels as a viewport's are: Mario Party 3's scenes zoomed to fill
// a wide window. camera_view_projection takes the zoomed screen as the whole screen, a camera on less of it as a piece.
// A game's patch sets it before each camera_view_projection; a game that never does has it at 1.
void camera_view_zoom(f32 zoom, s32 centre_y);
// The next camera_view_projection's camera starts a new shot, not drawn between the frame before's and its own: a game's
// patch says so when it draws the camera's piece another way from the frame before (Mario Party 3's Thwomp Pull's
// winning half, leaving the zoomed split screen).
void camera_view_cut(void);
// Whether a camera with this scissor is a half or a quarter of a screen split between players (an edge on the screen's
// middle, or one on a screen's edge and the other short of the far one, as a half sliding in) that can be drawn out to
// the window's side, while the picture is wider than 4:3. A game whose patch passes
// CAMERA_VIEW_SPLIT to camera_view_projection for it, and sets its scissor with camera_view_split_scissor, has it
// widened; one that doesn't keeps the piece at 4:3, as camera_view_scissor does.
s32 camera_view_split(s32 left, s32 right);
#define CAMERA_VIEW_SPLIT 2
// Whether the scene playing has its pieces drawn as camera_view_split's while its picture is held to 4:3 with black at the
// window's sides, each as large as on the console: for a scene whose pieces RT64 stretches to the window on the game's
// own scissors (Mario Party's Tipsy Tourney with its clouds kept to 4:3). A game's patch sets it as each scene starts.
void camera_view_split_4x3(s32 drawn);
// The camera's scissor, a piece of a split screen (camera_view_split) widened to the window's side, in a pass of its
// own (the depth image set to 0 and back to the one every Mario Party draws its 3D with); any other as
// camera_view_scissor sets it.
void camera_view_split_scissor(Gfx** gfx, s32 left, s32 top, s32 right, s32 bottom);
// Where a point the game puts at x in a piece of a split screen widened with camera_view_split_scissor, in the console's
// pixels as projected on the piece's own viewport (its middle at middle), is drawn in a HUD's 4:3 pixels: the piece's
// middle as far from the screen's middle as it is drawn (times how much wider than 4:3 the pieces are), x as far from it
// as the piece drew it. For a sprite a game places on a 3D point in a piece (Mario Party's Desert Dash's stick bubbles
// over each team), which otherwise stays where the 4:3 piece had the point, nearer the window's middle than its 3D.
f32 camera_view_split_x(f32 middle, f32 x);
// The frame is drawn: the camera of its last piece of a split screen is taken to draw the next one's last too, whose
// pass the HUD after it fits (camera_view.c). Called as the frame's last task is sent (gfx_tasks.c).
void camera_view_frame_end(void);
// The picture of the screen's size a split screen's pieces are drawn over: what the game drew from start to *gfx,
// rectangles in the screen's 320x240, is taken into a list of its own after them, the game's own skipped. In a picture
// wider than 4:3 its left half is moved out as far as the middles of the pieces at the screen's left move (as
// camera_view_split_scissor draws them), and its right half the same to the right, all placed from the window's centre
// as the pieces are (gEXSetRectAlign and gEXSetScissor at G_EX_ORIGIN_CENTER). What that leaves of the window, between
// the halves and past them to its sides, is filled with the band of it around the screen's middle, band pixels wide,
// again and again: a pattern that repeats every band pixels there goes on without a seam, and nothing the picture has
// behind a piece is drawn where there is no piece. Mario Party 2's Face Lift has a light behind each player's face and
// its bricks around the middle unlit, repeating every 40: each light stays behind its face, the wall goes on between and
// past them, and its two halves meet at the window's centre, under the pipe the game draws there. The list is in the frame's display list, after the game's commands, so it lives as
// long as the frame does. At 4:3, or in a picture held to 4:3, the game's commands are left as they are.
void camera_view_split_picture(Gfx** gfx, Gfx* start, s32 band);
// Which half of its split screen the scene playing draws with no triangle of no area in its pass, for a scene whose right
// half RT64 textured with what was drawn before it (camera_view.c says when): SPLIT_BARE_MIDDLE, a half from the
// screen's middle (or a pixel right of it); SPLIT_BARE_SLIDING, that and a piece from inside the screen's right half to
// its right side, as a right half slides in; 0, none. A game's patch sets it as each scene starts.
#define SPLIT_BARE_MIDDLE 1
#define SPLIT_BARE_SLIDING 2
void camera_view_split_right_bare(s32 bare);
// How far toward the window's sides RT64 draws an origin under the HUD placement, from 0 (all at the window's centre) to
// 1 (at its sides), as mp_hud_share returns it: a game's patch sets it before camera_view_split_scissor, which places a
// piece's inner edges so they land where they should whether RT64 fits the piece's pass to 4:3 or not. Until it is set
// they are placed for a fitted pass.
void camera_view_hud_share(f32 share);

#endif
