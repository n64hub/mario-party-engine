// A board's HUD at the picture's sides: in a picture wider than 4:3, the four players' panels (each a sprite group of
// the sprite manager) drawn at the window's left and right edges, as far in from them as they are from 4:3's on a
// console, the way the PC ports of N64 games that widen the picture draw a HUD. A picture at least as wide as the
// screen (a minigame's sky behind its 3D) is drawn stretched over the whole window wherever the game puts it. So is a
// minigame's corner HUD (each player's name and coins, in Mario Party's Grab Bag, Crane Game and Bash 'n' Cash) at the
// window's sides. A bar across the screen (Bobsled Run's progress bar between its two views, Mario Party 2's Sky
// Pilots' strip of clouds) is stretched over the window with what is on it. Everything else the sprite manager draws (text windows, menus, a minigame's other sprites, its timer)
// stays in the 4:3 middle, where RT64 draws a rectangle by default. The letters of the game's big messages (a minigame's winner's name and WINS!)
// stay there too, but reach out to the window's edges: they come in from five times their size, wider than the
// screen, and their outer letters were cut off at 4:3's edges.
//
// A game's hooks (its us.toml) call these natives, since the sprite manager's code is the decompilations' asm:
// - mp_hud_panel_at where the board sets a player's panel's place (MBStatusPosSet and its kin), with the panel's group
//   and where the board keeps the place it moves the panel by (two floats, x and y, in its status of the player): the
//   panel is drawn at the side its place is on, and a panel in the middle third stays in the middle. The board then
//   slides a panel by that place without the call: the place it set is the panel's corner, where the panel is drawn
//   from the window's edge, as it is further out (sliding in from off the screen). Moved in or down from there (a
//   minigame's teams in rows round the VS badge, a little in from the corners and lower), it is drawn in the 4:3 middle,
//   the alignment a fraction of the window between its edge and its middle. The board keeps where a slide ends in the
//   two floats after the place, and the alignment goes evenly from the one the slide's start has to the one its end
//   has, by how much of the way the panel has gone, so the straight line the game slides it in is a straight line in
//   any window: eased over the slide's first pixels alone, a panel ran sideways first and then turned to the middle.
//   Its corner is its place the next time it is drawn, or for a place off the screen, where it first stops on the
//   screen.
//   A panel is drawn whole wherever the window shows it, as a sprite reaching past 4:3 is (below): its rectangles are
//   moved right by mp_hud_sprite_reach and aligned as far back, under a scissor of the whole window. The game cut its
//   sprites off at 4:3's edges, or dropped them there, so the four panels flying out after VS lost their faces or their
//   numbers in a straight line inside the window. One that leaves past 4:3's edge is pushed out as it goes, so that
//   wholly past 4:3's edge it is wholly past the window's (panel_left): the boards keep their panels parked 90 to 120
//   pixels past 4:3's edges, which a 32:9 window reaches.
//   In a game frame it moves far in, all of it is unpaired from the frame before (panel_key), so it stays whole in
//   the frames between too. And it is paired with none of another player's, which draw the same back and digits: two
//   that swap places before a 2 vs 2 game had moved far where the other two had not, and as all four then flew out, one
//   panel's back was drawn halfway to the one under it, away from its numbers.
// - mp_hud_item_at where the board carries the item out of a player's panel (to over the character as it is used, a
//   short way out, or back in), before each move, with the item's sprite (a member of the panel's group) and where it
//   keeps its place in the group (two floats, x and y). Its place at the first carry since the panel's group was set
//   is where it rests in the panel, and wherever it is drawn away from there, carried or put somewhere by other code,
//   it eases into the 4:3 middle over its first CARRY pixels, further than the panel if it must: the board carries it
//   to its 4:3 places, over a character standing in the middle of the screen. Back at rest it is the panel's again.
//   A game whose hook says where each sprite is on the screen (mp_hud_sprite_at) has every item the board has moved
//   aligned by that instead: as the panel whose box (its place, a third of the screen wide and PANEL_H tall) it is in
//   or within NEAR of, and in the 4:3 middle further from them all.
// - mp_hud_item_carry where the board starts carrying a player's item, with how far it will: from there to its end the
//   item's alignment goes evenly from the one its start has to the one its end has, by how much of the way it has
//   gone, so the straight line the game moves it in is a straight line in any window. By the place it had reached
//   alone, the alignment bent it: over its first pixels only, or toward another panel it passed (Mario Party 3's
//   upper left item, drawn back to the right edge over the character). So an item flown from one panel to another
//   (Mario Party 3's Barter Box, its items put in the other player's panel) leaves the one panel where it is drawn and
//   lands in the other where that is drawn, rather than at its 4:3 place, which is inside it.
// - mp_hud_hand_read where the game reads the picture of the hand that carries a player's item, and mp_hud_hand_group
//   where it next sets a group's picture, the hand's group: that player's hand is drawn with its panel and eased as
//   far as the item, so it holds the item from where the panel is drawn to over the character. A game's hook calls
//   mp_hud_hand_read only for the player whose turn it is, whose item it is: another player's hand (a board's event
//   at their panel) stays where the game puts it, with the sprites it comes with.
// - mp_hud_side_sprites where a minigame has made its corner HUD, with where it keeps the indexes of the HUD's basic
//   sprites (the decompilation's esprite, each a group of the sprite manager) and how many: each is drawn from the
//   window's edge on the side its x is on, as far in from it as it is from 4:3's, as a panel at its corner. The game
//   puts them at hardcoded 4:3 places, so in a wider window they sat in its middle, the right ones over the scene.
//   mp_hud_side_group does the same for one sprite group a minigame made itself, with the x it put it at (Mario
//   Party 3's Rockin' Raceway, each player's portrait and carrots), and mp_hud_side_member for one member of such a
//   group, where one group holds the left corners and the right (Mario Party 2's Quicksand Cache: its counters stayed
//   at their 4:3 places, inside a wide window's corners).
// - mp_hud_split_group where a minigame drawn as a split screen (CAMERA_VIEW_SPLIT, patches/camera_view.c) has put a
//   sprite group over one of its pieces, with the x of that piece's middle: in a wider window each piece is drawn
//   wider and its middle moves out from the window's, so the group is moved as far, and stays over its piece's scene
//   rather than over 4:3's (Mario Party's Face Lift, each player's hand and score over their own face's quarter).
//   mp_hud_split_member does it for one member of a group whose members are over different pieces (Mario Party 2's
//   Dungeon Dash, each team's stick prompt).
// - mp_hud_slide_group where a game has made a sprite group it slides in from past the screen's left or right edge to
//   rest in the middle, with the x it comes to rest at: in a wider window it is drawn further out, by as far as the
//   window reaches past 4:3 where it is wholly past 4:3's edge and less the nearer it is to where it rests, so it comes
//   in at the window's edge and slides evenly to its place. Drawn at the game's own x, the title of Mario Party's
//   Peach's Birthday Cake, 284 wide, appeared 50 pixels inside a 16:9 window's left edge. mp_hud_slide_group_at does it
//   for a group of several sprites side by side, a name's letters, with the address of the one x the game moves them all
//   by: each is drawn as much further out as the others, and groups at the same x stay together (Mario Party 3's names
//   of Dizzy Dinghies' courses, each over its course's picture).
// - mp_hud_side_span_start and mp_hud_side_span_end around a stretch of a function that draws a HUD box in its own code
//   (texture and fill rectangles through the display list's pointer), with the side of the window it goes to: while the
//   scene around it is zoomed out to the window's sides, the box is drawn at that side's edge, as far in from it as it
//   is from 4:3's nearer edge, so one at 4:3's right goes to the window's left. The box's extent is read from its
//   rectangles each time it is drawn, and every scissor the stretch sets reaches the window's sides. Mario Party 3's
//   Picking Panic, each team's fruit counter, in its half's top right in 4:3, moved to the far top left, over the
//   zoomed canopy and clear of the basket (n64hub/mario-party-3-recomp#477).
// - mp_hud_bar where a minigame has made a bar across the screen of basic sprites, with where it keeps the indexes of
//   one of each of its pieces' pictures and the rows of the screen over it: every sprite drawn from those pictures is
//   stretched over the window (gEXSetRectAspect G_EX_ASPECT_STRETCH), and every other sprite drawn with its y on those
//   rows is aligned as far across the window as its x is across the screen, at its own size. The game puts the bar at
//   4:3's width, so in a wider window it stopped at 4:3's edges between views going on to the window's, its start and
//   finish with it. A sprite drawn from the bar's pictures under another group is stretched as well. A piece less than
//   BAR_GAP in from the screen's left edge is drawn from it, wider by as far (Bobsled Run's first tile, 8 in), so the
//   bar reaches the window's left edge as it reaches its right. mp_hud_bar_float does the same for a game whose
//   sprites' x and y are floats, their centre (Mario Party 2's), with one piece's basic sprite: Sky Pilots' strip of
//   clouds, ten tiles of one picture from 8 past the screen's left edge to 8 short of its right, its teams' icons
//   and its finish post over it. There a piece is also drawn to the screen's right edge from less than BAR_GAP short
//   of it, so the strip reaches the window's right edge as it reaches its left.
//   mp_hud_bar_floats is mp_hud_bar_float with several pieces, read as mp_hud_bar reads them: Mario Party 2's
//   Bobsled Run, its tiles from the screen's left edge to 8 short of its right and its finish line, a picture of its
//   own between them.
//   mp_hud_bar_follow (recomp_hud_bar_follow from a game's patch) says a sprite over the bar goes with another, its
//   lead: it is aligned by the lead's x, not its own, so the two stay as far apart as the game puts them. Each aligned
//   by its own x, they came apart by the stretch's share of the pixels between them: Bobsled Run's heads, 14 pixels
//   and 4 right of their sled in Mario Party, were 3 and 1 too far right of it in a 16:10 window, and the rear head,
//   10 left of its sled in Mario Party 2, 2 too far left.
// - mp_hud_group_killed where the sprite manager kills a group (HuSprGrpKill), and mp_hud_reset where it starts again
//   with no groups (its init, which forgets them without killing them), so a group the board's panels or hands, a
//   message or a corner HUD used is forgotten when it is freed, before the memory goes to another group.
// - mp_hud_sprite_start and mp_hud_sprite_end around the function that draws one sprite into the display list: for a
//   panel's sprite, RT64's rectangle alignment to the window's edge (gEXSetRectAlign) and every scissor until the end
//   aligned to the window's edges (gEXSetScissorAlign, then a scissor of the whole screen): the sprite pass's and a
//   sprite's own scissors stop at 4:3's edges, which would cut off a panel drawn out past them. After the sprite,
//   both go back to RT64's own and the scissor to the whole screen, the sprite pass's. A sprite the game draws nothing
//   of (the sprite manager calls the function for hidden ones too) has the commands it opened with taken back instead,
//   so it adds none: Mario Party 3's Mini-Game Records call it for over 200 such a frame, and their commands ran the
//   game's display list past its end into its heap, which crashed the game.
//   For every sprite, mp_hud_sprite_end also joins its strips. The sprite manager draws a frame a few rows at a time,
//   each strip a texture rectangle of its own rows loaded into TMEM (the whole frame won't fit), and RT64 draws a
//   magnified one at the window's resolution, filtered: each strip's last row was filtered with only itself, so a hard
//   line ran across the picture at each join (Mario Party's sky behind a minigame's rules, 160 by 120 drawn at twice
//   its size, 12 rows at a time: a line every 24 of the screen's 240). Where a strip goes on from the one above it (the
//   next rows of the same texture, as wide and at the same scale, from twice its size down to half), the one above
//   stops a texel short, the next starts a texel later, and between them the two rows each side of the join are loaded
//   and drawn over those two texels, filtered as one texture. A texel drawn a height not whole lines (Cast Aways' sky,
//   13/6 times as tall: 26 lines a strip, lines at 26 and 52 over its clouds) is taken as the nearest whole number of
//   lines, its texture coordinates moved as far, to within 1/32 of a texel: a texture rectangle covers whole lines, and
//   its texture coordinates start at the line its top is in, so a join edged part way down a line drew its rows a line
//   ahead and past the last one it loaded, with a step at each of its edges. Strips are loaded a few rows at a time
//   with a LoadTile, a 4-bit texture as 8-bit texels half as wide (its edge part way into one), or with a LoadBlock
//   from an image set at each strip's first row, whose join loads its rows as far into the strip above's image (Mario
//   Party 3's speech bubble in Chance Time: its outline, 192 texels of 4-bit colour indices in strips of 21 rows, had a
//   line across it at each join). As the bubble grows open, the game rounds each strip's height to whole lines, so a
//   strip's texture coordinates at its bottom edge miss the next one's first row by up to a texel, and the outline was
//   cut, thinner or thicker, at each join: there, the join starts where the strip above's coordinates go and steps to
//   the next one's at its bottom edge. A sprite's first strip joins the one under it while it is a texel tall or more,
//   cut short at the top of the screen or not, and is left out where its join covers it: Mario Party 3's Parasol
//   Plummet scrolls its wall up past the top of the screen in strips of 6 rows, and in the frames its top strip was cut
//   to a row or two it went unjoined, the strip under it started a texel higher, and RT64 paired that strip with none
//   of the frame before's, so the frames between left a row of the black behind the wall showing near the top of the
//   screen. To make room, its commands drop their syncs (RT64 has no use for them) and each
//   strip's texture image and tile settings that are the same as those already set. A sprite whose commands would still
//   not fit in their own place is left as it was.
//   A sprite drawn in triangles a few rows at a time is joined so too (join_triangle_strips), where its game's hook
//   tells the engine the frame's display list it is drawn into (mp_hud_sprite_list): Mario Party 3's Log Jam draws its
//   hills and grass, 320 texels of colour indices, in strips of 6 rows, each its own load and two triangles, and with
//   Texture Filtering at Original a hard line crossed them every 6 rows, the rows each side of it out of step
//   (n64hub/mario-party-3-recomp#466). The game's vertices are shared from one strip to the next, so each strip and
//   join is drawn from vertices of its own, put at the top of that list.
//   A sprite drawn in strips that grows or shrinks, at another scale than the last time it was drawn or the time
//   before, is drawn without joins. RT64 pairs each strip with the same strip of the frame before at its other scale
//   (its texels at its corners the same within a pixel's), so the sprite grows or shrinks whole over the frames
//   between, but which joins a sprite gets (join_height) changes from one game frame to the next as its scale does,
//   and a strip a texel short at a join in one game frame and whole in the next left, in the frames between, a line of
//   what lies behind it where the join had been: Mario Party's text window, as it closes before Toad in Mushroom
//   Village, showed a dark line across it at a row between two of its strips. Without joins its strips meet edge to
//   edge in every game frame. They come back a game frame after it stops, where it stands still. A sprite drawn for
//   the first time is drawn without joins too, which come back in its next game frame if it is at the same scale:
//   drawn with them, its strips lay otherwise in its first step of size than in its first frame, and it was unpaired
//   for it, so Mario Party 3's board title card, which appears at its own size and grows to 1.33 times it in the next
//   game frame, made that first step whole, held for a game frame (Chilly Waters' at 4096x2160: 291 pixels wide in
//   the dump, then 388 for three presents). Its first step now pairs and is drawn between (291, 315, 339), as every
//   step after it is.
//   A sprite that stood still with its joins and then grows or shrinks keeps them in its first step of size where
//   they are the joins it stood with (strip_layout's at the new scale the same as the last time), drawn over its
//   strips laid whole. Drawn without them, its strips lay otherwise than in the frame before and it was unpaired for
//   that step; paired so, each strip a texel short at each join in the one game frame and whole in the other, a line
//   of what lies behind would open at each join in the frames between. Mario Party 2's FINISH, standing at its own
//   size at the end of Bob-omb Barrage and then shrinking (240 pixels of the 320 wide, then 225), was drawn whole at
//   its first step in the frame between, held for a present (one of the 4 frames held amid motion on that play); now
//   it shrinks in every frame between. Its joins pair with those it stood with, its strips with the frame before's a
//   texel shorter at each end (RT64 pairs a rect at another scale by its texels at its corners, within a texel) and
//   with the next step's laid whole as these are. Where a join's rows are blended rather than opaque they are drawn
//   twice in that game frame, a line each side of the join.
//   A sprite whose strips lie otherwise than the last time it was drawn (as many that draw, each from the same texel,
//   the same joins) is unpaired from the frame before: its tiles take another pair key (unpair_tile, which draws the
//   same) until they lie otherwise again, as a scene's do (mp_hud_rescaled_start below), so RT64 pairs none of its
//   strips with that frame's and it is drawn where the game puts it. RT64 stopped comparing what said so before the key
//   twice, in N64Recomp-browser v0.333.0 and v0.341.0, and Honeycomb Havoc's lines (below) came back each time
//   (n64hub/mario-party-2-recomp#352, n64hub/mario-party-trinity-recomp#327). Before RT64 paired a rect at another
//   scale, every sprite in strips was unpaired at a new scale, and so stepped at the game's rate as it grew or shrank:
//   some of its strips had paired and others not, and Mario Party 3's speech bubble as it grows open in Chance Time
//   (4-bit colour indices in 5 strips), its title logo as it bounces after it lands, and a board's title card as it
//   grows in (Chilly Waters' picture in its frame, 8-bit colour indices in 15 strips of 8 rows) were drawn in the
//   frames between with some strips at the size of the game frame before and the rest at the new one, torn into bands.
//   One at another scale that is no picture behind the scene stays paired however its strips lie, as RT64 pairs its
//   strips at the new scale: Mario Party 3's Story Mode setup flies its character cloud in as it grows, its strips
//   laid otherwise in two game frames of three, and unpaired in those the cloud's body stepped at the game's rate while
//   its puffs slid (n64hub/mario-party-3-recomp#488).
//   One at the same scale whose strips only scrolled is left paired though they lie otherwise (scrolled): each strip
//   drawn both times near where it was kept its size, within the quarter pixel its sides are rounded to, but at the
//   edge of them all, where the game cuts a picture scrolling on or off the screen, and RT64 pairs each with the frame
//   before's by itself. A strip cut at the screen's left or top edge is counted by the texel it meets the next at,
//   which stays as the cut moves (strip_layout). Mario Party 3's Ridiculous Relay draws its scenery zoomed
//   (recomp_hud_scene_zoom) as two sprites in columns 40 pixels wide, its layers scrolling each at its own speed, the
//   first column cut at the left edge by more texels each game frame and a column gone off there drawn again at the
//   right: every game frame laid them otherwise, so the scenery was unpaired and stepped at the game's rate while the
//   course in front of it slid on every frame (n64hub/mario-party-3-recomp#467).
//   One whose joins came back or went since the last time is unpaired all the same: its strips are cut otherwise than
//   the frame before's, and paired with them it was torn into bands in the frames between (Mario Party 2's FINISH as
//   it comes up, n64hub/mario-party-trinity-recomp#334).
//   A sprite that is a picture behind the scene (mp_hud_sprite_width) is unpaired so too in a game frame its strips lie
//   otherwise against each other than the last time (their edges and texture coordinates from the first strip's
//   corner), and left paired where it moved whole, every strip as far, which RT64 slides as one. At another scale it
//   is a sprite growing or shrinking as any other: drawn without joins, and unpaired only where its strips lie
//   otherwise (strip_layout), its last layout kept beside where its strips were whichever way it was drawn; and a
//   strip the game cut at the screen's left edge is drawn uncut from the picture's first texel past it (uncut_left),
//   as the game cuts another texel there at each scale. Mario Party 3's title logo bounces to wider than the screen
//   and back (1.04, 1.19, 1.17 and 1.07 times its size): every one of those game frames was unpaired for its new
//   scale, so the bounce was held at the game's rate; now RT64 draws the frames between. Its opening zoom, from 2.3
//   times down, stays held: the game cuts it at the top, so its strips above the screen go and come, and shifts its
//   texels a row in some frames, so the strips lie otherwise. Mario Party 2's
//   Totem Pole Pound draws its backdrop of cliffs, 328 wide, in strips joined every few lines, and moves it up and
//   down with the camera by part of a line a frame: the game rounds each strip's edges to whole lines, so some strips
//   kept their size and texels and others didn't, RT64 paired the ones that did with the frame before's and slid them
//   over the frames between while the rest stood where the game put them, and a thin black line of the clear behind
//   opened across the window at each join slid away from the strip above it. So is a picture a game draws in its own
//   code (mp_hud_picture_start), by its first texture image: Mario Party 2's Honeycomb Havoc draws its sky, tree and
//   ground in 48 strips of five rows (func_8007A7FC_7B3FC) and shakes them up and down by under two lines each game
//   frame after a block is hit, every strip 4.75 or 5 lines tall in another order each time, and the same lines opened
//   across the window in the frames between. Each edge between its strips is first moved down onto a line's top, as a
//   view picture's is (mp_hud_view_picture_end below), and a join whose next strip then starts part way into its first
//   row loads the row under its four too, where its coordinates end (every join of a strip that loaded five rows does,
//   so a join's tile is the same in every game frame and RT64 pairs it: see join_strips): its strips, five rows each
//   loading six, are edged three quarters of the way down a line (at 4.75 lines and every 5 under it), so none was
//   joined, and each strip's rows were drawn from the line its top was in, a line ahead, its last line past the last
//   row it loaded: one row stretched over that line and a step under it, with the texture filter on a smeared band
//   across the window at every strip (every 45 pixels at 2160 lines, #272).
//   A sprite that is a picture behind the scene whose every strip under the first loaded only opaque texels (read
//   from its texture image as the strip's load and tile take them: 16-bit colours by their alpha bit, 32-bit by their
//   alpha byte, colour indices by their palette entry's, its image's segment as the commands set it) and that no
//   colour its combiner's alpha reads fades is overlapped as a view backdrop is (join_strips): each strip goes on a
//   line under the next, drawn over it, as Mario Party 2 draws every sprite blended (its render mode says nothing of
//   whether the sprite shows through). Such a picture growing or shrinking stays paired from its second step of size
//   on, every strip sliding over the frames between with no line between them, where it was unpaired at every new
//   scale and stepped at the game's rate while the scene in front of it zoomed on every frame: Totem Pole Pound's
//   cliffs as the minigame's camera pulls in on the players (8-bit colour indices from segment 2, n64hub/
//   mario-party-2-recomp#355). Its first step stays unpaired, as the strips the game frame before laid otherwise
//   than at the new scale opened a line where they slid. Moved at one scale it is unpaired where its strips lie
//   otherwise, as before: Honeycomb Havoc's, shaken, slid its strips 4 or 5 lines apart where they were paired.
// - mp_hud_sprite_shift, from a game's hook where the function that draws a sprite reads its x for the matrix it
//   draws a sprite through (two triangles, which RT64's rectangle alignment doesn't move: Mario Party 3's items in a
//   panel's item select), how far to move that x: as far in the screen's pixels as the alignment moves the
//   sprite's rectangles, so it is drawn where they would be. 0 for a sprite that isn't aligned. RT64 draws the sprite
//   pass's 2D through a projection it fits to the window, 4:3 in its middle, so a triangle moved past 4:3 shows there.
// - mp_hud_sprite_at, from a game's hook just before mp_hud_sprite_start, where the sprite is on the screen (its x and
//   y, in the screen's pixels), for its items as mp_hud_item_at says.
// - mp_hud_sprite_width, from a game's hook just before mp_hud_sprite_start, how wide the sprite is on the screen (its
//   frame's width by its scale; a game whose hook doesn't say has every sprite drawn as RT64 draws it). One at least as
//   wide as the screen is a picture behind the scene, and its rectangles are drawn stretched over the window
//   (gEXSetRectAspect G_EX_ASPECT_STRETCH) until the sprite's end. RT64 stretches a rectangle by itself only while it
//   covers the whole width of the screen's scissor, so such a picture moved a few pixels (Mario Party 2's Abandon
//   Ship's sky following the camera in its finish shot, from 0 to -6) dropped into the 4:3 middle, with the frame's
//   clear beside it, while the scene's 3D went on to the window's edges. In a 4:3 picture it is kept to 4:3
//   (G_EX_ASPECT_ADJUST): RT64 by itself would stretch the rectangles of one that covers the scissor's whole width,
//   only its middle showing between the black at the window's sides and what stands on it no longer on it (Mario
//   Party 2's Bumper Balloon Cars' sand under the cars).
// - mp_hud_sprite_scale, from a game's hook just before mp_hud_sprite_start, the sprite's scale across. One drawn
//   larger than its picture (a scale over 1) is never a picture behind the scene by its width: Mario Party 3's board
//   title card (a picture 226 wide) overshoots to about 1.6 times its size as it bounces in, wider than the screen, and
//   was stretched over the window for that game frame, wider by the window's aspect than the frames either side of it,
//   and unpaired from them by the switch (#126). Nor is one as wide as the screen stretched by RT64: it is kept to 4:3
//   (G_EX_ASPECT_ADJUST) until its end, since RT64 stretches by itself a rectangle that covers the screen's whole
//   width, as the card's strips do at its overshoot (-3 to 322), so it was stretched all the same: Chilly Waters' at
//   4096x2160, 562 to 584 pixels wide in the dump for that game frame where its own size makes it about 417, between
//   frames of 388 and 408; it now peaks at 396, drawn between. A game whose hook doesn't say has every sprite judged
//   by its width. One whose picture is as wide as the screen before its scale is a picture of the whole screen zoomed
//   in, and stays one, stretched over the window as it was before it grew: Mario Party 3's End of the Line shows its
//   winner's shot as a picture 320 wide, then zooms it to 355 under "WON!", and was kept to 4:3 for that, the shot
//   dropping into the window's middle 0.78 of it with black at its sides. One blown up to cover the whole screen both
//   ways is a backdrop, stretched over the window (Mario Party 3's board pause dim, Water Whirled's bubbles): the title
//   card is 120 rows, under the screen's height at its overshoot.
//   In a 4:3 picture its scale changes nothing: one as wide as the screen is kept to 4:3 as any other, since RT64
//   would stretch it by itself (Mario Party 3's title logo, which zooms in from twice its size). One up to two pixels
//   short of the screen is kept so there too, its rectangles rounding out to the scissor's whole width.
// - mp_hud_sprite_box, from a game's hook just before mp_hud_sprite_start, the left and right edges (in the screen's
//   pixels) of the box a sprite is drawn in where the game draws it there and not at its x (Mario Party's sprite
//   manager, a sprite with only the first of its two crop bits: its rectangles from the box's corners, an s16 each at
//   0x38 to 0x3E). One on the screen that reaches its side (or past it) is a picture behind the scene, and drawn as
//   one as wide as the screen is: stretched over the window, so a split screen's half's over its half widened to the
//   window's side. Mario Party's Desert Dash draws each player's sky so (two sprites, boxes 0 to 160 and 160 to 321, x
//   0 both): mp_hud_sprite_reach moved their x by as far as the window reaches past 4:3, which their rectangles don't
//   follow, and aligned them back as far, so the sky was drawn that far left of the 4:3 middle, the right half's top
//   right black past it (from 1436 of 1920). Its intro's vine wipe draws the halves in boxes that follow the vine (0 to
//   312 as it opens), which were kept to 4:3. Its zoom onto the Thwomp's drop draws the sky through a matrix (turned a
//   whole turn, a box of -240 to 560 shown at 1/1.4 its size down to its own), which RT64 fits to 4:3 and no rectangle
//   aspect stretches: mp_hud_sprite_reach widens its box about the screen's centre as far as the picture is wider than
//   4:3 (widen_picture), and mp_hud_sprite_end gives it back. Without, the sky came in from the window's sides through
//   the zoom, 79 of 569 columns black at each at its smallest. Any other boxed sprite reaches past 4:3 by its box, and
//   mp_hud_sprite_reach never moves it.
// - mp_hud_sprite_height, from a game's hook just before mp_hud_sprite_start, how tall the sprite is on the screen (its
//   frame's height by its scale). One half the screen wide (mp_hud_sprite_width) and at least as tall as it is a half's
//   picture, as a boxed one is, wherever the game puts it: stretched over the window. Mario Party's pause menu in
//   Mushroom Village tints Item List's page with two such sprites (its halves, x 0 and 160), and Current Standings'
//   with sprites as wide as the screen: Standings' tint covered the window, Item List's only the 4:3 middle, and its
//   left half, which mp_hud_sprite_reach took for one reaching past 4:3 (from its x less its width), was drawn a pixel
//   left of the right half, a line of the village between them down the middle. Mario Party 3 says it too: End of the
//   Line's views each draw their sky, and the fades over them (black into a tunnel, white before the finish), as a
//   160 by 240 sprite, which covered only the view's 4:3 part, black past it, while the game's hook said no height.
// - mp_hud_sprite_groups, from a game's hook just before mp_hud_sprite_start, the sprite manager's table of groups'
//   addresses, how many it holds and its groups' members' offset, to find a sprite's group (mp_hud_sprite_texels).
// - mp_hud_sprite_texels, from a game's hook just before mp_hud_sprite_start, the address of the sprite's frame's texels
//   and how many bytes of them to look at. A picture all of one colour (a window's tint) makes its group a window: only
//   the tint is stretched over the window, and where the game draws it on the screen (its texture rectangles within x 0
//   to 320) is kept at its end. The window's other sprites, its other pictures (its text, drawn into pictures as big)
//   among them, are drawn where the game puts them, in the 4:3 middle, in line with each other, under a scissor from its
//   tints' left edge to their right, stretched as they are (gEXSetScissorAlign from a fraction of the window to another):
//   none of them is drawn in the window's sides past its own tint. Stretched, the pause menu's Item List's text ("Coin
//   Box", "x 300") was drawn wider than and apart from the glove and coin beside it. The menu's page not shown waits off
//   the screen right of the one shown (the game draws a picture parked at x 320 from there on, and drops one wholly past
//   the left edge), and the page paged to slides in from the left: their sprites reached into the window's sides over
//   the other page's tint, the board names of Standings at the window's right over Item List, and the coin and the end
//   of an item's name ("ot" of Talking Parrot) at its left over Standings. A tint's tiles are turned (unpair_tint) every
//   other game frame, all tints in step, so RT64 pairs none of its rectangles with the frame before's:
//   all of one colour, every strip of every tint has the same texels, and RT64 paired strips of the sliding pages'
//   tints with others and drew them, between the game's frames, from moved texture coordinates past what they load,
//   strips missing as wide as a page slides in a frame. So the window's other sprites step with its tints in a game
//   frame any of them moved in (unpair_stepped, their tiles turned as a leapt sprite's are, in every other such
//   frame), and pair as before while they hold still. The page's text, drawn on the rows of its tints, stepped with
//   them already (RT64 takes a rect moved along its row onto most of the place of one at its scale left unpaired for
//   another picture come there), and so did a glove level with one of those rows, while the gloves between rows glided:
//   Item List's fourth row of gloves (No Koopa, No Boo) stood up to 15 pixels apart from the others as the page slid. A
//   picture of a group with no such tint (a minigame's sky) is stretched as before.
//   Such a picture drawn from the top of the screen across its width (a backdrop) whose last rows
//   stop up to 8 lines short of the bottom edge has its lowest strips go on to that edge, drawing the same rows of the
//   picture over more lines: Shy Guy Says' sea, 160 by 118 drawn at twice its size, covers 236 of the 240 lines, and
//   in the 4 under it the game's dark fill showed through the waves drawn over it, a dark blue band along the bottom
//   of the screen, across all of it in widescreen. So does one from one side of the screen whose strips stop up to 8
//   pixels short of the other, to that side: Abandon Ship's sky, 320 wide, moved to x -6 in its finish shot, stopped at
//   314, and the frame's clear showed past it, a dark blue band down a wide window's right edge (picture_to_sides).
//   mp_hud_group_killed and mp_hud_reset forget a window.
// - mp_hud_picture_start and mp_hud_picture_end, from a game's hooks around a function that draws a picture behind
//   the scene in its own code, not through its sprite manager, with the address of the display list's pointer it
//   draws through: in a 4:3 picture its rectangles are kept to 4:3 (G_EX_ASPECT_ADJUST) until its end, as a sprite's
//   picture is. Mario Party 2's func_8007A7FC_7B3FC draws Balloon Burst's platforms and pumps, gauges and all, as 46
//   rectangles a few rows each, each covering the scissor's whole width: RT64 by itself stretched them over the
//   window, the gauges a third wider than the 4:3 middle the scene's 3D (their needles) is drawn in, the needles off
//   them. In a wider picture, one whose rectangles reach across the screen (a backdrop) goes on to its bottom and sides
//   as a sprite's picture does (picture_to_bottom, picture_to_sides) and is stretched over the window
//   (G_EX_ASPECT_STRETCH): RT64 by itself stretches only a rectangle reaching the scissor's right edge, and Mario Party
//   2's Honeycomb Havoc draws its sky, tree and ground with it from x 0 to 319 and 2.5 lines short of the bottom, so
//   they stayed in the 4:3 middle with black beside and under them. In a scene zoomed whole (recomp_hud_scene_zoom) it
//   is zoomed as much as the scene instead, as mp_hud_zoomed_picture_end zooms one: stretched, Mario Party 2's Speed
//   Hockey's rink, the ice and its lines (its walls and players kept to the scene's zoom), had its lines as far
//   apart as the window is wide and its centre circle a wide ellipse.
//   mp_hud_view_picture_start and mp_hud_view_picture_end, from a game's hooks around a function that draws a picture
//   from a viewport (its four floats' address: left, top, right and bottom) and cuts its strips off at the screen's
//   left and top edges in its own code, with the picture's corners as the function will put them and how far into
//   what it writes its gDPSetScissor is: one that reaches past those edges is drawn whole, the viewport moved right and
//   down by as far as it reaches past them (its top left where it is and its bottom moved twice as far, so the strips
//   wholly above the screen are drawn too: see mp_hud_view_picture_start) and its rectangles aligned as far back
//   (gEXSetRectAlign), and the viewport and that scissor put back at the end. Cut, each strip started on another
//   texel in every game frame as the picture moved or grew, and RT64 paired none of them with the frame before's: Mario
//   Party 3's Bobbing Bow-loons' brick wall
//   (func_8004BCE4_main), as the minigame's opening zooms out over it, stepped once a game frame while the towers in
//   front of it moved on every frame. One that would reach past 1023 moved, which a corner's 12 bits can't hold, stays
//   cut. In a 4:3 picture its rectangles are kept 4:3 (G_EX_ASPECT_ADJUST) till mp_hud_view_picture_end, moved or not:
//   one the screen's size covers the scissor's width, which RT64 stretches over the window, and the wall, as the zoom
//   stopped, snapped to a window's width over 4:3's wider. mp_hud_view_picture_end joins the picture's strips as mp_hud_sprite_end does a sprite's, each edge between
//   two of them first moved down onto a line's top, the strip under it starting as much further into its texture:
//   Mario Party 3's Bounce 'n' Trounce draws its curtains and cloud canopy as a 320-texel picture 1.47 times its size,
//   five rows a strip (each loading six, the next strip's first too), its edges every 7.33 lines, part way down one,
//   so none was joined, and each strip's coordinates started at the line its top was in, a fraction of a texel back
//   from the strip above's: a faint line ran across the canopy's blurred edge at every one. In a picture
//   mp_hud_view_picture_start started (a backdrop, opaque) each strip goes on under its join and each join a line
//   under the strip after it, drawn over them in turn: a strip whose edge moved
//   onto another line changed height by one, RT64 paired it with nothing (drawn where the game frame has it) while its
//   join, paired, slid there from its place in the frame before, and a black line opened between them across the
//   window in the frames between, the tent's backdrop seamed as the canopy zoomed. A strip loaded from row 0
//   of an image set at its own first row is read as loaded from the first strip's image, as many rows on (one_image).
//   mp_hud_strips_picture_start, with the display list pointer's address and a key of the caller's (the function's
//   address), starts such a picture with no viewport to move, its strips joined at mp_hud_view_picture_end and, while
//   its scale or place changes, unpaired from the frame before as a sprite drawn in strips at another scale is: Mario
//   Party 2's Grab Bag draws its arena (the crowd, the ring and its floor) as a 320 by 240 picture of 48 strips of five
//   rows, six loaded, each from an image set at its first row, grown up to five times its size as the camera zooms in
//   (func_80104D8C_10E39C_GrabBag), and the ring's front rows again in front of the players
//   (func_801054D4_10EAE4_GrabBag): at any size but its own a thin dark line ran across the window at many of its
//   strips' edges, and, joined, still in a frame between the game's now and then as it zoomed or moved, where RT64
//   paired some of its strips and joins with the frame before's and not others (a strip whose height changed pairs with
//   nothing). mp_hud_wide_strips_picture_start does the same for a picture that fills the screen, and stretches it over
//   the window in a picture wider than 4:3 until mp_hud_view_picture_end: Mario Party 2's Bowl Over draws its backdrop
//   in strips short of the scissor's right edge, which RT64 by itself left 4:3 (func_80105EE4_140274_BowlOver). Its
//   strips go on to the screen's right edge as a backdrop's do (picture_to_sides), and its scissor with them
//   (scissor_to_side): stretched, the column they stopped short of was a black line down the window's right edge, 4
//   pixels wide at 1280x720, beside the sky.
//   mp_hud_view_picture_tiled, from a game's hook just before mp_hud_view_picture_start, has the picture it starts, in
//   a picture wider than 4:3, kept its own shape (G_EX_ASPECT_ADJUST) and repeated out to the window's sides: once
//   its strips are joined, each of its texture rectangles is drawn again as far left and right as the picture is
//   wide, as RT64's extended one (gEXTextureRectangle) where its own is drawn, as many times as reach the window's
//   sides, all under a scissor out to them, so a picture of a pattern the screen's width goes on past 4:3 at its own
//   size as it zooms. Stretched over the window instead, Mario Party 3's Bobbing Bow-loons' brick wall had its bricks
//   as much wider as the window is, so the minigame was held at 4:3, black past the wall where its 3D towers and
//   clouds went on.
//   mp_hud_list_picture_start and mp_hud_list_picture_end do the same for a picture a game writes into a list of its
//   own that it calls from the scene, ended by its own gSPEndDisplayList and written from the list's start again each
//   frame, and stretch it over the window in a picture wider than 4:3, as a sprite's: from a hook at the function's
//   start with the address of the list's pointer, and one where its gSPEndDisplayList is written with that command's
//   address and the list's size. The list is moved two commands on to make room for the aspect's at its start, with
//   AUTO put back before its end, only while it still fits. Mario Party's Desert Dash draws each player's sun as
//   rectangles in such a list (func_800FB750_DesertDash): each half of the screen widened to the window's sides
//   (patches/camera_view.c's split screen), its sun stayed in the 4:3 middle, over the sky stretched beside it
//   (mp_hud_sprite_box).
// - mp_hud_message_group where the game's message module makes the sprite group of a message's letters (Mario Party's
//   GMesFontCreate), with the group and its members' offset in it: in a picture wider than 4:3 its letters are drawn
//   out to the window's edges, under a scissor aligned to them (as a panel's), in the 4:3 middle still. The game
//   draws such a message from five times its size down to its own (WINS!, after a minigame), its outer letters past
//   the screen's edges, and cuts a texture rectangle off at x 0 in its own code (gSPScisTextureRectangle), so
//   mp_hud_sprite_reach, from a game's hook just after mp_hud_sprite_start, moves a message's sprite drawn as
//   rectangles right by as far as the window reaches past 4:3 (its x, an s16 at the address given, put back by
//   mp_hud_sprite_end), and draws its rectangles as far back left, with no origin (gEXSetRectAlign), so RT64 doesn't
//   put them on its grid of the console's pixels, which 4:3's left edge is off at 16:9: it is drawn where it was, and
//   cut off at the window's edge, not 4:3's. mp_hud_sprite_reach_float does the same for a game whose sprite's x is a
//   float (Mario Party 2's SprDisp, whose PutSprite cuts a rectangle off at x 0 too: Game Setup's cards, sliding in
//   from past the screen's left edge, were cut off at 4:3's). One further left than that is moved right by its width
//   more (reach_whole), so the game cuts nothing off it anywhere in the window. A strip the game cuts is as wide as
//   what is left of it, so where a sprite's left edge came past the cut its strips went from cut to whole, their two
//   edges moving by different amounts, and RT64 paired none of them (matchRectScrolls): the title of Mario Party's
//   Peach's Birthday Cake, wider than the window reaches past 4:3, stood still for a frame partway through its slide.
//   In a 4:3 window too, which cuts such a sprite where the game does.
//   PutSprite cuts a rectangle off at y 0 the same way, and a sprite drawn in strips (a texture rectangle a few rows
//   each) cut there changes from one game frame to the next: the strip at the cut shorter each frame, and the ones
//   under it joined (join_strips) at rows that move with it, so RT64 paired none of them across the game frames
//   (matchRectScrolls pairs a rect with one of the same size and texels).
//   mp_hud_sprite_lift_float, from the hook after mp_hud_sprite_reach_float, moves such a sprite (drawn as rectangles,
//   up to the screen's height tall, starting above its top and reaching into it) down by whole pixels till its top is
//   in the screen (its y, a float at the address given, its centre, put back by mp_hud_sprite_end), and aligns its
//   rectangles as far back up (gEXSetRectAlign, x as mp_hud_sprite_reach_float aligned it): drawn where it was, whole,
//   and cut off at the window's top edge by its scissor. Mario Party 2's Mario Land menu slides its wooden sign up past
//   the screen's top, 15 strips 10 rows each, and the frames between the game's drew it torn into strips, stretched
//   rows and gaps. mp_hud_sprite_lift, after mp_hud_sprite_reach, does the same for a game whose sprite's y is an s16
//   (Mario Party's func_80068410): the shooting star over the title of its Eternal Star, falling in from past the
//   screen's top, moved once a game frame. mp_hud_sprite_left and mp_hud_sprite_right, from a game's hook where the sprite manager drops a
//   sprite wholly off the screen (its left past 320, its right before 0), say where the window's edges are in the
//   sprite's x, moved or not, so one in the window's sides is drawn: in an online match the play window's, which every
//   copy shares, since what the game drops stays in its memory.
//   Every other sprite in the 4:3 middle (none of a panel's, a side's or the bar's) is drawn the same way, where the
//   game puts it and cut off at the window's edges: Shell Game's coins, poured from past the screen's top-left corner
//   into the player, were cut off at 4:3's left edge, and those wholly past it not drawn. Only one that reaches past
//   4:3's edges (by its x from mp_hud_sprite_at or mp_hud_sprite_reach, and its width), since each one drawn this way
//   adds up to 18 commands to the game's display list: every one in the middle drawn so ran a board's list (4,096
//   commands in Mario Party) past its end into the game's heap as the minigame roulette came up, and crashed it.
//   One that did reaches once more in the game frame after it is back inside 4:3, since RT64 draws the frames between
//   two game frames under the later one's scissor (Mini-Game Land's apples, turning back in past 4:3's edge with the
//   camera, were cut off at it in those). Its scissor is placed from the screen's centre, not aligned to the window's
//   edges, which RT64 puts at the HUD's aspect (16:9 by default): in a window wider still, they were cut off there.
//   The game's own scissor for the sprite (its group's clip rectangle), which a game's code writes after
//   mp_hud_sprite_start, is still aligned to the window's edges: mp_hud_sprite_scissor, from a game's hook just after
//   it, writes one of the whole window after it when it is the screen's whole width (Mario's Puzzle Party's large sky
//   cloud was cut off at 16:9's left edge in a 4096x2160 window).
//   A sprite drawn through a matrix (two triangles: turned, or flipped, rects 0 to mp_hud_sprite_reach and
//   mp_hud_sprite_reach_float, whose y is the s16 or float after its x) is grouped under an ID of its own
//   (gEXMatrixGroup) until mp_hud_sprite_end, from the sprite's address, so RT64 pairs it only with itself in the frame
//   before, and one not drawn in that frame with nothing. Untagged, RT64 paired each such sprite with any of the frame
//   before's alike (the same texture settings and as many triangles), the nearest it found: Mario Party's Buried
//   Treasure kicks up puffs of dirt where each player digs (one sprite each, from a pool), and a puff that came up at
//   one player in a game frame was paired with one dying at another player across the arena, so in the frames between
//   it was drawn sliding over the bare rock between them, a brown streak there and gone again. A sprite drawn at least
//   16 pixels from where it was drawn last (a pool's sprite put at another player) takes a new ID, and is drawn where
//   the game puts it. One that moved less is always drawn partway in the frames between: left to RT64's own rule
//   (G_EX_COMPONENT_AUTO), a sprite setting off from rest by 5 pixels or more is drawn at its new place at once, and
//   Mario Party 3's Copy and Erase stars on Select a File were ahead of their panel, whose rectangles went partway, for
//   a frame as it slid out. Each one adds 4 commands to the game's display list, and a hidden one none.
// - recomp_hud_widest, from the engine's patches/board_back.c, the widest the picture is drawn. In a 4:3 picture (a
//   board's opening scene's map is no wider than 4:3, with black at the window's sides) the panels stay where the game
//   puts them, inside 4:3 with the scene, rather than out over the black. In a picture drawn no wider than an aspect
//   past 4:3, in a window wider still, they go to its edges rather than the window's, aligned from the window's centre.
//   src/wipe.cpp asks it too (picture_is_4x3, picture_short_half).
// - recomp_hud_sprite_nudge, from a game's patch that places a sprite at a float x the sprite manager takes only whole
//   pixels of, with the sprite, how many quarter pixels right of its whole pixel x it is (0 to 8), and whether it
//   jumped since the frame before: mp_hud_sprite_end moves the texels of its texture rectangles that much right, their
//   texcoords back by as many as the quarter pixels cover, and leaves their edges on the whole pixels the game gave
//   them. RT64 draws a texture rectangle's edges on whole pixels in the game's own frames, so edges moved by quarter
//   pixels were put back on them, and the frames between, sliding from there, stood still or stepped back at each game
//   frame. A rectangle whose texcoords moved by a fraction of a texel has its texture slid by RT64 in the frames
//   between, and its edges moved by whole pixels, so a sprite the game scrolls by a fraction of a pixel a frame moves by
//   as much in each one, and evenly in the frames between. A sprite that jumped has its tiles unpaired from then on
//   (unpair_tile), the other way each time, as a rescaled one does (End of the Line's line between its views, Mario
//   Party 3's minigame, 4-bit colour indices, was paired on), so RT64 pairs none of its rectangles with
//   the frame before's and draws it where it now is; it is unpaired that way alone, not as a sprite whose strips lie
//   otherwise (join_strips). Mario Party's Piranha's Pursuit scrolls its jungle backdrop, two copies of a picture as
//   wide as the screen side by side, by 1.5 pixels a frame: the game moved it 2, 1, 2, 1 whole pixels, so between the
//   game's frames it slid at twice the speed in every other one, and as it wrapped each copy jumped a screen's width,
//   which RT64 slid across the screen in the frames between (patches/widescreen.c in that game). The game cuts the
//   left copy at the screen's edge, its strips starting another texel each game frame, which took the other palette
//   each time as strips laid otherwise: in every wrap its nudge's palette was 0, two in four, RT64 paired it with
//   none of the frame before's, and it stood where the game put it while the right copy slid on, a dark line down the
//   jungle between them (n64hub/mario-party-recomp#377). Nor is a nudged sprite's picture widened to the screen's side
//   it stops up to 8 pixels short of (picture_to_sides), which the other copy covers: as the backdrop wrapped, the right
//   copy, coming within 8 pixels of the left edge, was drawn on to it over the left copy, and then the left copy, cut by
//   the game at x 0, was drawn on to x 320 for the six game frames it ended 1 to 7 short of it, standing still over the
//   right copy, then stepped back 9 to where the game put it. In the frames between, where RT64 paired one copy and not
//   the other, the frame's black showed between them for two of the window's frames (n64hub/mario-party-recomp#377
//   again). A rectangle of a nudged sprite the game cut at x 0, its texcoord there as far into the picture as it cut,
//   is drawn uncut, its left edge that far past the screen's, as RT64's extended rectangle (gEXTextureRectangle, after
//   a gEXEnable at the sprite's start), as Vine With Me's are (mp_hud_uncut_start): RT64 pairs a rectangle that
//   changed its width only where its held edge's texel moved as far as its other edge, within a quarter pixel, and the
//   nudge moved the texel by its quarter pixels too, half a pixel more or less in every frame of a scroll of 1.5. So as
//   the left copy narrowed to the last few pixels of its picture, RT64 paired it with none of the frame before's and
//   drew it where the game put it while the right copy slid on: the black between them, up to 9 pixels wide at the
//   left edge, for five of the window's frames (n64hub/mario-party-recomp#377 once more). Uncut, it is as wide in
//   every game frame, and RT64 slides it as it slides the right copy. It holds until it is called again; mp_hud_reset
//   forgets it, as does a call with a sprite of 0.
// - recomp_hud_sprite_trail, from a game's patch, with a nudged sprite that jumped since the frame before and how many
//   pixels aside of where it jumped to it would be had it gone on: the next time it is drawn, nudge_sprite draws it
//   once more there after it, as RT64's extended rectangles (their edges signed, that place being off the screen), its
//   tiles the way they were before it jumped, which RT64 pairs with the frame before's and slides on to there in the frames
//   between, while the sprite itself, its tiles the other way, is drawn where it jumped to. Two copies of a picture as
//   wide as the screen side by side, one jumping to the far side as the other comes to cover the screen, leave the
//   near edge bare in the frames between unless the one that jumped is there too: in Piranha's Pursuit's jungle
//   backdrop the left copy jumped to the right while its right edge was still up to a game frame's scroll inside the
//   screen, and the right copy's left edge, sliding from there to past the screen's, left the black behind them
//   showing in a sliver up to 2 of the window's pixels wide at the left edge in the frames between, in some of its
//   wraps (n64hub/mario-party-recomp#377 again). It counts for that one draw. The game draws neither a sprite it
//   places wholly off the screen nor so its trail, so the patch keeps both copies' whole pixels a pixel inside the
//   screen, its nudge's quarters (up to 8) making up the rest: at most 4, the copy leaving the left edge, placed at
//   -320, went undrawn with its trail, and the left edge was bare in the frames between, at 3 of a race's 15 wraps.
// - recomp_hud_sprite_lower, from a game's patch that places a sprite at a float y the sprite manager takes only whole
//   pixels of, with the sprite and how many quarter pixels below its whole pixel y it is (0 to 4): the next time it is
//   drawn, mp_hud_sprite_end moves the top and bottom edges of each of its texture rectangles that much down, so the
//   sprite keeps its outline and the joins of its strips. It counts for that one draw (mp_hud_reset forgets one not
//   drawn). For a game built with RT64's sub-pixel texture rectangles, which draws a rectangle at its quarter-pixel
//   edges and its texture from its top; the sprite is drawn upscaled too (gEXForceUpscale2D, from mp_hud_sprite_start
//   to its end), since RT64 samples a rectangle drawn a texel a pixel on the screen's grid of the console's pixels,
//   wherever its edges are, and its picture still stepped a whole pixel at a time. Without these, a sprite the game
//   bobs by a fraction of a pixel a frame stepped by whole ones and held still between, which at four or five times the
//   console's height reads as a jitter. Mario Party's minigame roulette bobs its banner (the Lakitu figure, the sign it
//   holds up and the sign's words) by up to 5 pixels on a sine (patches/roulette_banner.c in that game).
// - mp_hud_sprite_fraction, from a game's hook where its sprite manager has the float left and top edges on the screen
//   of the sprite being drawn as texture rectangles (between mp_hud_sprite_start and its end), before it takes whole
//   pixels of them: a sprite glides from the draw after one whose edges moved (since a draw before it) until they have
//   stood still for GLIDE_STILL draws, and on while it stands between whole pixels; a gliding one is placed as
//   recomp_hud_sprite_lower places one (above, drawn upscaled), the quarter pixels right of its whole-pixel left edge
//   and below its top one, so its picture moves by quarter pixels as the game moves it. Its edges, not its own place,
//   since a sprite moves with its group's place and grows with its scale too. A sprite the game glides by less
//   than a pixel a frame otherwise stood still for a game frame or more and then jumped a whole pixel, four or five
//   at a window's height, while the 3D around it moved on smoothly: Mario Party 2's Mini-Game Land slides its cloud
//   panels and its character select's board and portraits in by fractions of a pixel a frame as they ease to a stop,
//   and its Mini-Game Park zooms in on a tree of apple icons and bobs a thought bubble and a hand over it. A sprite
//   that stands still at a whole pixel, as most of a HUD does, is drawn as before.
//   mp_hud_sprite_across and mp_hud_sprite_strip do the same for a sprite manager that writes each strip's texture
//   rectangle from float edges, each taken to its whole pixel apart: mp_hud_sprite_across, from a hook where it has
//   the left and right edges, before its strips, and mp_hud_sprite_strip, from a hook just after it wrote a strip's
//   rectangle (its address), with the strip's float top and bottom. The first strip's four edges count for whether the
//   sprite glides, and a gliding one has each edge of each strip at its own quarter pixel, not the whole sprite moved
//   by its left and top edges' quarters: a sprite that grows or shrinks moves its edges by different fractions, and its
//   right and bottom ones stepped by whole pixels all the same. An edge the game cut at the screen's is left as it is.
//   Mario Party 3's M.P.I.Q. breathes the cloud around its quiz board, a sprite in strips, at 1.02 times its size
//   give or take 0.02 on a sine 72 game frames long (func_80107168_mpiq): each of its edges moved about 2 lines each
//   way, held still for some 10 game frames and then jumped a whole line, a stepped pulse at 120 Hz while Toad bobbed
//   smoothly beside it (#386 in that game).
// - recomp_hud_sprite_zoom, from a game's patch that zooms the picture behind a scene about the screen's centre until
//   it reaches the window's sides, with a sprite drawn over that picture and the same zoom (1 or less for none): each
//   time it is drawn, its texture rectangles are zoomed as zoom_to_sides zooms a picture's (below), under a scissor out
//   to the window's sides, a scissor of the screen's whole width the game sets for it widened to the window's, its
//   strips joined first as every sprite's are (above), and nothing else this file does to a sprite is done to it.
//   Unjoined, with Texture Filtering at Original, Mario Party 2's Looney Lumberjacks' river bank, zoomed to the
//   window's sides and grown by the game for the winners' close-up, had a hard line across the window at every join,
//   its ferns cut and shifted at each (#316 in that game). It holds until it is called again; mp_hud_reset forgets
//   it, as does a call with a sprite of 0. Mario Party's party ending on Wario's Battle Canyon draws the stage as five
//   opaque sprites over its map, which is zoomed to the window's sides (patches/background.c in that game): unzoomed,
//   they stood as a stepped 4:3 box of the same sky and canyon at a smaller size, with hard seams around it.
// - recomp_hud_scene_zoom, from a game's patch as a scene starts whose 4:3 picture and 3D it zooms together about the
//   screen's centre until they reach the window's sides, up to an aspect (its widest; 0 for none): every sprite the
//   scene draws as a picture as wide as the screen, and every one a game's hook says is drawn behind its 3D
//   (mp_hud_sprite_behind), is zoomed as recomp_hud_sprite_zoom zooms one, by the window's aspect over 4:3 up to that
//   widest, without a call for each; one drawn over the 3D (a score, a timer) is left where it is, the HUD. Mario Party
//   2's minigames whose backdrop is one painted picture the size of the screen, the players standing on it in 3D
//   (Bumper Balloon Cars' sand, Balloon Burst's platforms), were drawn at 4:3 with black at the sides, and some of them
//   draw it in pieces narrower than the screen (Toad in the Box's stage), which stood at 4:3's places, smaller, inside
//   the zoomed rest. A piece of the picture drawn over the 3D is the game's to name: a sprite by its hook
//   (mp_hud_sprite_behind; Speed Hockey's walls inside its rink), one sprite by its patch (recomp_hud_sprite_zoom), and
//   what a function draws in its own code by mp_hud_zoomed_picture_start and mp_hud_zoomed_picture_end (below), which
//   zoom it by the scene's zoom while there is one (Hammer Slammer's items in their painted frames, Give Me a Brake!'s
//   desert, Archer-ival's wall). A sprite half the screen wide and as tall as it is a piece of the picture too, unless
//   it is of one colour (a window's tint): Mario Party 3's Eatsa Pizza draws its pizza as two such halves on a plate
//   the screen's size, and left to the sprite's own widening a 32:9 window stretched each to its side while the plate
//   was zoomed. One drawn in triangles, which have no texture rectangles to zoom, is zoomed by the game itself where
//   its hook calls mp_hud_sprite_zoom_fields with its place and scales (Log Jam's hills and grass). A picture a
//   function draws from a viewport (mp_hud_view_picture_start) or in strips that fill the screen
//   (mp_hud_wide_strips_picture_start) is zoomed with the scene at mp_hud_view_picture_end and not moved, tiled or
//   stretched: Winner's Wheel's star behind the wheel, grown past the screen, was stretched over a 32:9 window three
//   times as wide as high, and Three Door Monty's wall, stretched, was twice as wide as the zoomed players before it.
//   A zoomed picture's tiles are each cut (SetTileSize) to the last row and column the game's rectangles drawn from
//   it reach where no other rectangle of the picture (by its texture image) starts inside that edge to go on from it
//   (cut_past_edges). Zoomed, a rectangle's lines and columns no longer fall a texel a pixel, and RT64 filters its
//   last line and column with the row and column past them, which the game loads and never shows: the next strip's
//   first where one goes on from it, but past the picture's edge whatever its load took from beyond the picture. Mario
//   Party 3's Three Door Monty loads the last strip of its sky and roofs, a picture 51 rows tall, from row 47 to 51 and
//   draws rows 47 to 50 over the top of the wall: zoomed 1.16 times in a 16:9 window, row 51, other bytes past the
//   picture, was filtered into its last line, a speckled black, red, green and blue line across the tops of the
//   doorways and both banners (n64hub/mario-party-3-recomp#468). A tile that wraps or mirrors is left as it is.
//   A sprite's is cut at its picture's own last row and column, by the size its game's hook says it is drawn at
//   (mp_hud_sprite_width, mp_hud_sprite_height): what the rectangles reach changes with the sprite's scale, so one that
//   grew or shrank had a tile of another size in most game frames, which RT64 pairs with nothing. Mario Party 3's
//   Picture Imperfect shrinks the portrait to copy into the middle of the screen, and grows it back at the end, a
//   step a game frame in every window that zooms its scene or holds it at 4:3, and smoothly in a 4:3 window
//   (n64hub/mario-party-trinity-recomp#1005).
//   A widest of 4:3 itself holds the scene whole at its own size, zoomed 1 times: its picture stays 4:3 where the game
//   draws it, not stretched over the window as a picture as wide as the screen otherwise is, and its pattern
//   (recomp_hud_scene_pattern) goes on past its sides to the window's, for a scene whose 3D the game's patch draws to
//   the window's sides at its own size and whose picture's sides need not zoom to meet them. Mario Party 3's Hide and
//   Sneak, its stage's front and wooden floor a picture under 3D curtains, zoomed 1.78 times lost the rock's top and
//   the curtains above it, and stretched unzoomed drew the floor's planks and the stage front's blocks 2.67 times as
//   wide in a 32:9 window (n64hub/mario-party-3-recomp#462).
// - recomp_hud_backdrop_zoom, from a game's patch after a function has drawn a picture as wide as the screen in its own
//   code behind a scene that is not zoomed (its 3D drawn wider, at its own size), with the address of the display
//   list's pointer and where the picture starts in it: the picture zoomed about the screen's middle until its width
//   reaches the window's, as much of its top and bottom cut off as the window is wider than 4:3, its strips joined
//   first, as mp_hud_zoomed_picture_end zooms one (zoom_to_sides, below). The game's patch asks it only where its
//   2D Backgrounds option says to zoom. Mario Party 2's Rainbow Run's sky, clouds and land far below scrolling behind
//   the rainbow, was the picture turned back at 4:3's sides, as in a mirror (#368 in that game).
// - recomp_hud_scene_centre, from a game's patch as a scene starts, with the line of the 4:3 screen (0 to 239) its
//   scene zoomed whole (recomp_hud_scene_zoom) is zoomed about, 0 for the screen's middle: that line stays where it is,
//   and the zoom cuts as much less off the side of the picture it is nearer, as much more off the other. The game's
//   3D is the game's to zoom about the same line (its camera's viewport). Mario Party 2's Balloon Burst draws each
//   pair's pressure gauges on lines 200 to 222, below its platforms, and zoomed 1.34 times about the middle in a 16:9
//   window the lines from 210 were cut, the gauges' lower halves with them (#349 in that game).
// - recomp_hud_scene_pieces, from a game's patch as a scene starts, says whether its scene zoomed whole
//   (recomp_hud_scene_zoom) is drawn in pieces of the screen, each under a scissor of the game's own, that are zoomed
//   each about a line of its own (piece_centre, below: its middle while it is half the screen or less, its top once it
//   is the whole screen): each texture rectangle drawn under a scissor of the game's is zoomed about that line of the
//   scissor's rows (zoom_to_sides, below), and kept to those rows, out to the window's sides. The game's 3D is the
//   game's to zoom so too (each piece's camera about the same line). Mario Party 3's Picking Panic draws its teams'
//   halves so, and zoomed 1.33 times about the line between them in a 16:9 window, the upper half lost its canopy's
//   top and the lower its flowers and basket, each half's 2D spilling over the other's; the winners' half, grown to
//   the whole screen, lost the top of their victory jump (n64hub/mario-party-3-recomp#477). The sprites outside the
//   zoom a game hands to mp_hud_sprite_piece_float move down with a grown piece, so they stay on it.
//   recomp_hud_scene_centre's line is not used while it is on; it is off till a game says otherwise.
// - recomp_hud_panels_kept, from a game's patch as a scene starts, says whether the players' panels in it stay at the
//   window's sides wherever the game moves them: drawn from the window's edge as at their corners, never eased into
//   the 4:3 middle (mp_hud_panel_at). In a scene that lines the panels up down one side and moves one along it, the
//   move is no team row's: Mario Party 2's Last 5 Turns, zoomed to a wide window's sides, lists the four players'
//   places down its left, then takes the one the guest picks up from its row to the top, and the panel, moved up from
//   its corner, slid back into the 4:3 middle away from the column it left (#256 in Mario Party Trinity). It is off
//   till a game says otherwise.
// - recomp_hud_scene_pattern, from a game's patch as a scene starts, with how wide a pattern repeats across the sides of
//   the picture of a scene zoomed whole (recomp_hud_scene_zoom), in pixels of the 4:3 screen (0 for none): each
//   texture rectangle of that picture, and of a piece of it the scene zooms with it, that reaches the screen's left or
//   right edge is drawn again beyond it as many times as reach the window's side, each copy that much of its edge,
//   zoomed with it (zoom_to_sides, below), so the pattern goes on to the window's sides where the window is wider than
//   the scene's widest, and the game's patch draws no black there. Mario Party 2's Speed Hockey's stadium walls, two
//   columns of bricks (14 pixels) at each side of the rink, were black past 1.55, where the lights along the rink's top
//   wall are still in view. A copy is three commands more in the game's display list for each rectangle, each side.
// - recomp_hud_scene_sides, from a game's patch after recomp_hud_scene_pattern, for a pattern that doesn't go on as
//   copies of itself: whether its copies alternate mirrored, each odd one turned about its edge with the one before it,
//   and a floor under it, from its first row on: the address of a table of the floor's squares, a row of it for each
//   of the screen's rows from that one down, and of FLOOR_LISTS lists of FLOOR_COMMANDS commands the game's patch
//   holds for the floor's pieces (zoom_to_sides and floor_pieces, below). Mario Party 2's Toad in the Box's stage, past
//   1.5: its curtains' folds and the drape above them stepped at each copy of a fold, and its floor's checker, a
//   floor in perspective, went on as a sawtooth (#354). recomp_hud_scene_pattern turns both off.
// - recomp_hud_scene_patches, from a game's patch as a scene starts, after recomp_hud_scene_zoom (which clears them),
//   for a picture that goes on past its sides neither as one pattern nor mirrored: a table of the picture's own pieces
//   and where each is drawn again, at its own size, past the picture's sides out to the window's (ScenePatch and
//   draw_patches, below), and lists of the game's patch to draw them in. Mostly with a scene held whole at 4:3 (a
//   widest of 4:3 itself), so nothing of its picture is cut. Mario Party 2's Deep Sea Salvage and Balloon Burst and
//   Mario Party 3's Stacked Deck and Three Door Monty were zoomed until they reached a wide window's sides, or as near
//   as what must stay in view let them, which cut their clouds, balloons, ? marks and roofs at the top and left black
//   at the sides besides: a strip of sky with no cloud in it, a course of bricks or a row of a checkered floor goes on
//   instead (n64hub/mario-party-trinity-recomp#1035). Each patch says which picture of the scene it is a piece of by
//   how many rows that picture has, so a front strip's pieces aren't cut from the backdrop behind it.
//   A patch may land on the picture itself, over what its painter cut off at its sides: Mario Party 2's Rakin' 'em In
//   has tree trunks that end at 4:3's left and right edges, and leaves of its own trees are drawn over where they end
//   (n64hub/mario-party-trinity-recomp#1037). Where that is on rows of the picture drawn after the piece's own, the
//   piece is drawn once the whole picture is, its texture loaded again (draw_patches).
//   Of a picture with SIDES_LEAST patches or more the two sides are composed from them once, in the last list's memory,
//   and drawn as two pictures in strips (compose_sides, below): patch by patch, Mario Party 2's Grab Bag drew one frame
//   a second in a 32:9 window once its camera closed in. A texture pack that replaces the picture's own textures doesn't
//   replace those of its sides.
// - recomp_hud_scene_soft_patches, from a game's patch after recomp_hud_scene_zoom (which clears them) and
//   recomp_hud_scene_patches (whose lists it uses), for a painting whose own pieces can't meet without a line between
//   them: a second table of pieces of one of the scene's pictures (SoftPatch), painted over one another in its order,
//   each fading in over a few pixels at its edges, or an ellipse. The two sides are composed from them as above, in
//   16-bit colour (paint_soft). In Mario Party 2's Balloon Burst the hills beside the picture stepped in colour from
//   block to block, in upright lines, and Hot Bob-omb's crowd was cut off along the edges of square blocks, with bare
//   floor in places; now the hills pass into each other, and the crowd is whole Bob-ombs of the picture's own, one
//   before the other (n64hub/mario-party-trinity-recomp#1122).
// - recomp_hud_scene_shade, from a game's patch after recomp_hud_scene_patches, for a picture whose patches go on from
//   what was painted for 4:3: black laid over the picture and its patches past 4:3's sides, none at the side itself and
//   more with each pixel out to a darkest at a width, as dark from there to the window's side (draw_shade). What the
//   scene draws after the picture, its 3D and its HUD, is not shaded. In Mario Party 3's Eatsa Pizza the bottles, the
//   fork and the pizza cutter are cut off at 4:3's sides, and the table past them goes into shadow instead of on
//   brightly beside half a bottle (n64hub/mario-party-trinity-recomp#1037).
// - mp_hud_patches_picture, from a game's hook before the end of a picture the scene draws at a place and scale of its
//   own (a camera closing in on a painted stage), with the rows its patches name it by, where the picture's own pixel
//   0, 0 is on the 4:3 screen and how many of the screen's pixels one of its own is: that picture's patches are then in
//   its own pixels and move and grow with it. It holds for that picture only. Each of its rectangles the game cut at the
//   screen's left edge is drawn from the picture's first texel past it: Mario Party 2's Grab Bag's arena, its camera
//   closing in on the players, ended at 4:3's left edge with black beside it, its right side going on past 4:3's
//   (n64hub/mario-party-trinity-recomp#1033). Rows that name no patch (1) do that alone.
// - mp_hud_sprite_behind, from a game's hook before mp_hud_sprite_start, says whether the sprite about to be drawn is
//   drawn behind the scene's 3D (Mario Party 2's sprites of attribute 0x4000, which SprExec chains into the list
//   SprLayerHook draws before the models), or is a piece of the scene's picture drawn over it; it holds for that sprite
//   only.
// - mp_hud_sprite_held, from a game's hook before mp_hud_sprite_start, says that the sprite about to be drawn is HUD
//   kept at its 4:3 place and size though it is as wide as the screen, as an enlarged one is: neither a picture
//   stretched over the window nor one zoomed with a zoomed scene. It holds for that sprite only. Mario Party 3's Story
//   Mode Stamp Card is a sprite 320 wide, the card short of its edges, and the stamps put on it are HUD: stretched as a
//   picture its round slots were ovals, the stamps round beside them, and zoomed with the opening its labels were cut
//   off at the window's top and bottom (n64hub/mario-party-3-recomp#485).
// - mp_hud_rescaled_start and mp_hud_rescaled_end, from a game's hooks at the start and the return of a function that
//   draws a scene as texture rectangles in its own code, with the address of the display list's pointer it draws
//   through, a key of the caller's (the function's address) and the scale the scene is drawn at (its bits, as the
//   game holds it): while that scale changes from one game frame to the next, the scene's rectangles are unpaired
//   from the frame before, as a sprite drawn in strips at another scale is, so RT64 draws each where the game put it.
//   RT64 pairs a texture rectangle with the one of the frame before that drew the same tile at the same place, or
//   at another scale with the same texels at its corners, and draws it between the two in the frames between the
//   game's; one it can't pair it draws where the game put it. A scene cut into many rectangles (Mario Party 3's Vine
//   With Me, its vines, leaves and the checkered band between its halves, zooming in on the winner) has some of its
//   rectangles paired and some not as it grows, so in the frames between the game's some were drawn between the two
//   sizes and the rest at the new one: the band broke into pieces with a step between them, and a dark line ran down
//   from the goal ledge. Every tile a rectangle in the span is drawn with has its pair key turned, game frame by game
//   frame of a new scale (unpair_tile), which draws the same. The scene steps at the game's frame rate
//   while it zooms, as on the console, and is paired again once the scale holds. Vine With Me has since drawn its zoom
//   uncut instead (mp_hud_uncut_start, below), which pairs every rectangle of it, and so has Toadstool Titan
//   (mp_hud_uncut_rect). This flipped the tile's mirror bit
//   until N64Recomp-browser v0.333.0, whose RT64 pairs rectangles whatever a mirror bit without a mask says: Mario
//   Party 3's Toadstool Titan, zooming in on the winner, had some of its room's rectangles paired again and some not,
//   a step across its walls and a dark band along the screen's bottom in the frames between
//   (n64hub/mario-party-3-recomp#412). A zoomed picture drawn from the same start (mp_hud_zoomed_picture_end, from the
//   same hook after this) has its strips' own unpairing (unpair_rescaled) leave its tiles as they are in a frame this
//   turned them in: turned again there, they were turned back, and Toadstool Titan zoomed to a wide window's sides had
//   a black line down the left and along the top in the frames between, where its edge strips were drawn at the new
//   size and the rest between the two.
// - mp_hud_uncut_start and mp_hud_uncut_end, from a game's hooks at the start and the return of a function that draws
//   a scene as texture rectangles in its own code and cuts those that reach past the screen's left or top edge at it,
//   with the address of the display list's pointer it draws through and a key of the caller's (the function's
//   address): each rectangle the game cut there is drawn uncut, as RT64's extended one (gEXTextureRectangle, three
//   commands as the game's are, its edges signed), its edge as far past the screen's as the texels the game cut off
//   it reach, from the texel it began at in the game frame before, or else 0. Its own in the frame before is the
//   nearest drawn from the same texture and tile with the same texels at its lower right, which a cut at its upper left
//   leaves as they were (within a texel and its corner's rounding); a call that drew nothing leaves the last's. The
//   scissor cuts it where the game did, so the picture is the same. A rectangle the game cut has another texel at its
//   cut edge in each game frame of a zoom, and RT64 pairs a rectangle at another scale only with one of the same texels
//   at its corners: Mario Party 3's Vine With Me, zooming in on the winner on the goal ledge at the screen's right,
//   draws its vines, leaves and ledges in some 250 rectangles, and the third of them the zoom pushed past the screen's
//   left and top edges went unpaired, so the scene was kept unpaired whole (mp_hud_rescaled_start) and stepped at the
//   game's frame rate. Uncut, each rectangle pairs with itself and grows smoothly with the rest in the frames between.
//   A rectangle the game moved both edges of to 0 shows nothing, and is left as it is. A tile size the game sets just
//   after loading its texels (gDPSetTileSize after gDPLoadTile) reaches out to the farthest column and down to the
//   farthest row the game set the same (its texture, tile and upper left corner) to in any of these scenes in the last
//   120 calls that drew (some 2 seconds), as far as the texels loaded reach: Vine With Me draws its winner's banner,
//   its row of tiles and the platform under the winner in strips loaded the same way in each game frame of the zoom,
//   and sets a strip's lower edge a row higher in some than in others, and the platform's right edge at column 62 in
//   some and 63 in others (of 0 to 64 it loads, as far as the strip reaches at that scale), and RT64 hashes a tile's
//   texels to its edges and pairs a rectangle only with one of the same, so those strips went unpaired and stepped at
//   the game's frame rate: the platform stood where the next game frame has it while the scene around it was drawn
//   between the two (n64hub/mario-party-3-recomp#287). A size the game sets a single column or row farther than that
//   is held where it was: the row of tiles is sized a row farther in a few game frames of the zoom, rows it loaded but
//   drew in no frame before, and that strip went unpaired in the first of them. The right edge is held only where the
//   tile starts at the first column loaded, whatever texel size the two are in: 4-bit texels are loaded as 8-bit ones,
//   two to each, and until those were counted Vine With Me's two heads on the band between its halves, 4-bit pictures
//   mp_hud_spanned_end cuts to column 17 at some scales of the zoom and 18 at others, went unpaired in about every other
//   game frame of it and stood ahead of the band in the frames between (n64hub/mario-party-trinity-recomp#834). The
//   start sends a gEXEnable before the scene.
// - mp_hud_uncut_rect, from a game's hook just after its function wrote a texture rectangle, between
//   mp_hud_uncut_start and mp_hud_uncut_end, with the address of the display list's pointer it draws through, the
//   rectangle's edges as the game worked them out before it cut them (quarter pixels, signed) and the texels its upper
//   left corner has there (10.5): the rectangle just written is drawn with those, as RT64's extended one, and
//   mp_hud_uncut_end leaves it as it is. For a scene whose function leaves out a piece wholly off the screen, where
//   the game's hooks have it drawn too: mp_hud_uncut_end works out a cut edge from what is left of the rectangle, and
//   nothing is left of that one. Mario Party 3's Toadstool Titan zooms its room, 8 by 6 pieces, in on the winner. A
//   piece that had just left the screen was in the frame before and not in this one, so in the frames between the two,
//   where the rest of the room was drawn partway, nothing was drawn at the side it left by, a black strip up to 4
//   of 640 pixels wide. The room was kept unpaired as it zoomed (mp_hud_rescaled_start) and stepped at the game's
//   frame rate, sliding against the players, who are drawn between.
// - mp_hud_uncut_split, from the same hook as mp_hud_uncut_start, with its key and the first row of a split screen's
//   lower piece, for a scene that draws both pieces: each rectangle whose top is on that row or under it is drawn with
//   its tile's pair key another (KEY_LOWER, which draws the same), so RT64
//   pairs the rectangles of each piece only with that piece's. The game's last setting of the tile, unpaired, goes before
//   the first of them, and its own is put back before the next rectangle of the upper piece and at the scene's end; to
//   make room the scene's syncs are dropped, and one that would still not fit is left as it was. RT64 pairs look-alikes
//   that moved together by the move most of them share, and failing that, by a farther move they share: Vine With Me
//   draws each piece's canopy, olive layer and far trees as rows of strips 150 pixels wide, the same few textures in both
//   pieces, and as a player fell in a piranha plant's pit the lower piece scrolled 2 pixels a game frame while the upper
//   one held. Each piece's move took half of the look-alikes, not most, and the move of about a strip's width that lays
//   each strip on its neighbour in both pieces won, so in the frames between whole columns of the canopy slid most of
//   their width, the dark behind them showing in their place (n64hub/mario-party-3-recomp#287). A rectangle drawn in a
//   scissor the scene set whose top is on that row or under it lies in the lower piece too, wherever its own top is:
//   Mario Party 3's Picking Panic draws its lower piece's scene from above the split and lets the scissor cut it there,
//   so its upper rows would otherwise be paired with the upper piece's.
// - mp_hud_sprite_unpair_moved, from a game's hook just before it calls mp_hud_sprite_start, for a scene of many
//   sprites that look alike moving together: the sprite is paired only with itself. RT64 pairs a texture rectangle
//   with the frame before's nearest of the same look, so a sprite that moved paired with a look-alike that stood
//   nearer its new place, and in the frames between the game's was drawn sliding from there. Every tile the sprite's
//   rectangles are drawn with takes a pairing of the sprite's own, one of 63, in the tile sizes (below). It took them
//   in its palette (but for 4-bit colour indices) and its mirror bits, which RT64 has since stopped comparing (below).
//   A sprite first drawn takes the one no sprite has been drawn with for longest, so no two of a scene's have the same
//   while it marks no more than there are, and each keeps its own while it moves less than its longer side each way
//   from one game frame to the next, or lands within that of where its last step would have taken it, or steps as the
//   marked sprite drawn just before it did, which kept its own, within its longer side (Mario Party 2's cloud signs
//   that ask how many will play: each icon on a sign, drawn after its cloud, sets off from rest with it farther than an
//   icon's side), so RT64 draws it between its own two places, at whatever scale. Its places are where it is on the
//   screen, not where a reaching sprite's rectangles are drawn (sprite_reach), and one that ever reached past 4:3 keeps
//   reaching (sprite_reach_kept), so its rectangles never leap as it stops or starts. One that moves farther (a pool's
//   sprite put somewhere else) takes another, and is drawn where the game puts it; one cut into
//   another number of strips as it grows or shrinks keeps its own, the box around them having moved as little. Mario
//   Party 3's Story Mode and Party Mode setups fly their cloud menus in and out, each a puff, a green border and a row
//   of stars cut into dozens of rectangles of a few textures, by about 11 pixels a frame and growing as they come, and
//   drop clouds of puffs in and shrink them away: paired with look-alikes beside them, a menu's border stood apart
//   from it in the frames between, a column of its stars out of line, a white line through it, a cloud's puff out of
//   its outline and a notch in the middle cloud's top edge. Unpairing such a game frame instead stepped its sprites at
//   the game's frame rate, and as the Lakitus carrying the clouds glided on every frame, a few pixels of sky opened
//   between each and its cloud in the frames between. Given out in turn, round and round, a pairing came back while the
//   sprite that had it was still drawn: Mario Party 1's results screen marks some 40, and the second time it was up a
//   row's coin had another row's. RT64 pairs a rectangle that moved by its own side or more only where no other has
//   its look, or where the one nearest it moved alike, so that coin stood apart from its count as its row slid in
//   (n64hub/mario-party-recomp#381). mp_hud_reset forgets every sprite's pairing.
//   The pairing goes into the sprite's tile sizes (shift_tile_sizes): each tile size set in it moved on by as
//   many texels as its pairing, and each rectangle drawn with it its texture coordinates as far, so it samples the
//   texels it did, while RT64 pairs a rectangle only with one of the same tile size. RT64 has compared neither the
//   mirror bits nor, but for 4-bit colour indices through the TLUT, the palette since N64Recomp-browser v0.334 (Mario
//   Party 3 v0.2.99), and so paired the sprites with their look-alikes again: Mario's Puzzle Party's Lakitus, each
//   over its own board, were drawn in the frames between partway over the next board, two over one board and none over
//   the one beside it, and a sky cloud put back in at the left, past the window's edge, slid there from the middle of
//   the sky where its sprite was a small cloud the game frame before (n64hub/mario-party-3-recomp#414). It goes into
//   the tiles' pair key too (own_key): since N64Recomp-browser v0.341.0 RT64 pairs rectangles at two scales whatever
//   texel their tiles start at, and that cloud slid in from the small one's place again.
// - mp_hud_cursor_at, from a game's hook where a list's cursor is placed in each game frame, with a key of the caller's
//   (the list's address) and the row the cursor is on, and recomp_hud_cursor_at, a native the patches call, the same:
//   a cursor on another row than the last time leapt, and every sprite drawn in that game frame (from the call until
//   a sprite is drawn a second time) is unpaired from the frame before, its tiles turned (KEY_LEAPT, so a tint's
//   turn never cancels it), so RT64 draws each where the game put it. In the game frames after, while the
//   calls go on, they stay as they are, turned or not, and the next leap turns them back: a cursor that steps in
//   back-to-back game frames, each of them turned, would have the two paired again. A game frame with no call draws
//   them unturned, and calls with no sprite drawn between are one game frame's. Mario Party 3's minigame roulette
//   steps its hand and green highlight down its list of names a row (20 lines) at a time and wraps from the last name
//   to the first, the highlighted name's window drawn unlike the others (green, in front): RT64 paired the hand with
//   itself and the highlighted window with the one highlighted the frame before, so in the frames between it drew
//   both halfway between the rows (at the wrap, halfway up the list over the middle name), the name's text sliding
//   over the row beside it or gone from its green bar. Unpaired at each step, the hand and the highlight move a row at
//   a time as on the console, and the names stay put. A step of a row glided before (Mario Party Trinity's v0.1.41 at
//   120 Hz showed the text slid and gone); the first call with a key only records its row. mp_hud_reset forgets every
//   list's. Its Bowser Event's list of what Bowser may do steps the same way, in a scene of its own.
// - mp_hud_loaded_start and mp_hud_loaded_end, from a game's hooks at the start and the return of a function that
//   draws a picture in strips in its own code, with the address of the display list's pointer it draws through (at
//   the start): every tile in the span sized (SetTileSize) past the texels the LoadTile before it loaded, in the same
//   texel size, is cut to them. A game that sizes a strip's tile a row taller than the rows it loaded draws the same on
//   the console, its texture rectangle never reaching that row at a texel a pixel, but RT64 draws a rectangle between
//   the game's frames at a fraction of a line where it moves, and filters its last line with the row under it, which
//   holds whatever TMEM had there: Mario Party 3's Chance Time machine, 172 pixels wide in strips of 4 rows of 8-bit
//   colour indices, each tile 5 rows tall, had a magenta line across it at every strip's bottom as it dropped in. Cut
//   to its rows, the tile clamps there (a tile with no mask is clamped), so that line is filtered with its own row.
// - mp_hud_spanned_start and mp_hud_spanned_end, from the same hooks, for a picture whose strips load rows or columns
//   their rectangles stop short of: every tile in the span that clamps in t, sized (SetTileSize) past the last row its
//   texture rectangles reach (from t, by dtdy, to each one's bottom edge), is cut to that row, and every tile that
//   clamps in s, sized past the last column they reach (from s, by dsdx, to each one's right edge), to that column.
//   The console filters a rectangle's last line at a texel a pixel and so stops short of the row under the
//   rectangle's bottom edge, but at a higher resolution RT64 samples lines nearer that edge and filters them with the
//   row under it, which the picture didn't mean to show: Mario Party 3's Vine With Me loads its leaves' second strip
//   from row 15 to 30 and draws it to row 27.5, so above 320x240 a dashed green line ran across the canopy and the
//   background behind it in both halves of the screen, plainest as it zoomed in on the winner. Cut to row 27, the
//   tile clamps there. A rectangle's last column is the same at its right edge: Mario Party 3's Picking Panic draws
//   the last columns of a picture of bushes 115 columns wide at the left of the winners' screen, its last strip
//   loaded to column 115, a column past the picture, so with its texture filtered (Texture Filtering at Original) a
//   dark line ran down the bushes' right edge there. Cut to column 114, the tile clamps there. A rectangle drawn
//   smaller than its texels (a step of more than a texel a pixel) reaches on the console only the texel its last
//   pixel samples, a pixel short of its far edge, and is cut to that: Mario Party 3's Messy Memory sizes each
//   player's glove cursor (a picture 32 texels square) 33 texels each way, and as FINISH shrinks the gloves their
//   rectangles, cut to whole pixels, reached into texel 32 at their far edges, though the console's last pixel stays
//   on texel 31: above 320x240 RT64 sampled texel 32, the next row's first texel at the right and whatever TMEM held
//   below, a thin dashed line down each glove's right edge and a fainter one under it. An edge where another
//   strip of the same picture (by the address of the SetTImg it was loaded from) starts on the last texel drawn or
//   the next is a join and is left whole: Picking Panic's sky and canopy load each strip a texel past both edges to
//   filter across into the next.
// - recomp_hud_front_pictures, from a game's patch as a minigame's overlay is set up, says whether that minigame draws
//   pictures as wide as the screen in front of its scene (a frame over it, the dark of a room around a light), not
//   behind it. Such a picture is drawn on the scene, whose 3D is widened to the window: stretched across the window,
//   its lines no longer ran over the scene's own, and held to 4:3 it stopped at 4:3's edges with the scene bare past
//   them. While it is on, a sprite picture as wide as the screen (mp_hud_sprite_start) is drawn at the screen's aspect
//   (G_EX_ASPECT_ADJUST), on the scene where RT64 puts the game's 3D, and after each of its texture rectangles as wide
//   as the screen mp_hud_sprite_end adds two more: the rectangle's first column drawn from 4:3's left edge out past
//   the window's (from the screen's centre, gEXSetRectAlign, under a scissor of its own, as src/wipe.cpp draws a
//   wipe's sides) and its last column from 4:3's right edge out past the window's, each with its texture coordinates
//   held on that column (a step of 0 across), so whatever the picture is at its edges carries on to the window's.
//   mp_hud_front_picture_start and mp_hud_front_picture_end, from a game's hooks at the start and the return of a
//   function that draws such a picture in its own code, with the address of the display list's pointer it draws
//   through, do the same for what that function draws, and add nothing where it drew no texture rectangle as wide as
//   the screen. Mario Party 2's Lights Out draws its room's front railing and its dark corners as a sprite picture
//   in front of the 3D, and the dark around the players' lights in its own code: at 16:9 the railing was stretched
//   wider than the room's 3D and the dark cut off at 4:3's edges, a grey band of the room at each side.
// - recomp_hud_picture_sides, from a game's patch as each scene starts, says what a 4:3 picture (recomp_hud_widest) has
//   at the window's sides: 0 black, as before; 1 a picture as wide as the screen with its edges carried to the
//   window's, as recomp_hud_front_pictures carries them (a title on white, its sides white); 2 what the scene draws
//   there itself: a map behind it zoomed past 4:3's sides (patches/board_back.h's board_back_zoom_held: a board's
//   opening scene), or a picture as wide as the screen that a function draws in its own code, zoomed about the screen's
//   centre until its width reaches the window's, as much of its top and bottom cut off as the window is wider than 4:3,
//   by mp_hud_zoomed_picture_start and mp_hud_zoomed_picture_end from a game's hooks at the function's start and return
//   with the address of the display list's pointer it draws through (Mario Party's clouds behind Tipsy Tourney's four
//   views); in a scene zoomed whole (recomp_hud_scene_zoom) they zoom it as much as the scene, whatever its sides. Its
//   strips are joined first, as mp_hud_picture_end joins its picture's, each tile sized at the rows its load filled
//   (loaded_sizes), and the joins zoomed with them: with Texture Filtering at Original, Mario Party 2's Archer-ival's
//   brick wall and bushes, each strip drawn from a tile a row taller than its load filled, had a line at every join,
//   dark or in the colours of the targets drawn before them (#318 in that game). Each of its texture rectangles is rewritten as RT64's extended one (gEXTextureRectangle, three commands as
//   the game's are), its edges zoom times as far from the centre, its texture stepped as much less a pixel and each
//   edge's texel the one the game drew there, so strips that met still meet and its texels are sampled as the game's
//   were, under a scissor out to the window's sides. One already extended and placed where it is written (an uncut
//   one, mp_hud_uncut_end, from hooks at the same places, before these: Mario Party 2's Toad Bandstand's jungle) is
//   zoomed the same way. What else the scene draws, its 3D, its HUD and the game's other
//   sprites, keeps its 4:3 size and place either way. And it isn't a 4:3 picture to src/wipe.cpp, whose wipe then
//   covers the window and which leaves its sides as the scene draws them, not black.
// - mp_hud_rowed_start and mp_hud_rowed_end, from the same hooks, for a picture whose strips each load their own rows
//   and size the tile they draw from at row 0, as many rows tall: every such tile in the span is sized at the rows
//   the LoadTile before it loaded, and the t of each texture rectangle drawn from it goes as far on, so each draws the
//   same texels (a tile samples t less its top row). RT64 pairs a texture rectangle with one of the frame before by
//   its size, texels and tile, and strips sized alike are told apart by their texels alone: Mario Party 3's Spotlight
//   Swim draws its spotlights' light over the pool as 60 strips 320 pixels wide and 4 lines high, two rows of a
//   160 by 120 picture each (func_8010BA6C_spotlight_swim), and as the lights moved, a strip took on the texels
//   another strip a few dozen lines away had held in the frame before, was paired with it and, in a frame between
//   the game's, drawn on its way from there: a band of strips across the pool, a bright line above it and a dark one
//   below. Each at its own rows, a strip pairs only with itself. Each strip's LoadTile and tile also reach a row
//   further each way, as far as the picture's other strips load, its rectangles' t staying at its own rows: filtered
//   with only its own two rows, each strip's light stepped at the next, a hard edge every four of the N64's lines
//   (36 pixels at 2160), banded across the spotlights; with the rows beside it, the light goes on across the edge.
//
// RT64 reads extended commands only after a gEXEnable in the same display list, so each start sends one.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "display_list.h"
#include "rewind_keep.h"

using namespace mp_display_list;

namespace {
    constexpr int PANELS = 4;
    // A panel is as wide as about a third of the screen: its place (its left edge) plus half that is its middle.
    constexpr int32_t PANEL_HALF = SCREEN_W / 6;
    // A sprite group's count of members, a u16, in every game.
    constexpr int GROUP_COUNT = 0x0A;
    // How many messages' groups are kept: Mario Party's message module keeps up to 16 groups a message, and two
    // messages may be up at once.
    constexpr int MESSAGES = 32;
    // How many windows (groups that drew a picture of one colour, mp_hud_sprite_texels) are kept, and how many of a
    // window's pictures of one colour: Mario Party's pause menu has two pages, one tint each (Item List's in two halves).
    constexpr int WINDOWS = 16;
    constexpr int TINTS = 4;
    // The most members a group of the sprite manager's table is taken to have, past which its address isn't a group's.
    constexpr uint16_t GROUP_MOST = 256;
    // How many groups that slide in are kept (mp_hud_slide_group): a title's few, or a screen's: Mario
    // Party 3's choice of a course has five, its title, three names and a picture.
    constexpr int SLIDES = 8;
    // Half the screen, from its left edge to its centre, where a rectangle aligned to the screen's centre is placed from.
    constexpr int32_t HALF = SCREEN_W / 2;
    // The furthest a message's sprite is moved right: a texture rectangle's x (10.2) stops at 1023, and a message's
    // letter is less than 320 wide.
    constexpr int32_t REACH_MOST = SCREEN_W;
    // How far past the window's edges a reaching sprite is still drawn, out of sight, in the screen's pixels: the game
    // drops a sprite left of the screen's x 0, so one moved only as far as the window reaches is dropped as it leaves
    // the window's left edge, and RT64 has nothing to pair it with as it enters, and draws it where the game put it
    // while the rest slide. Mini-Game Land's tree room turns its trees up to 45 pixels a game frame, and an apple is 24
    // wide.
    constexpr int32_t REACH_SPARE = 64;
    // The last whole pixel a texture rectangle's x (10.2) holds.
    constexpr int32_t RECT_MOST = 1023;
    // How many sprites mp_hud_sprite_unpair_moved marked keep reaching once back inside 4:3 (sprite_reach_kept), until
    // the sprite manager starts again: each adds up to 18 commands to the game's display list in every game frame it is
    // drawn, and a game's own list has room for a few hundred more, not one per sprite of a scene.
    constexpr size_t REACH_KEPT_MOST = 48;
    // How far in from its corner the game moves a panel before it is drawn wholly in the 4:3 middle: as far as Mario
    // Party 2's 1 VS 3 teams move the lower right panel, 8 in and 2 up (a 2 VS 2 game moves the lower panels 16).
    // Further, that panel stopped half eased, out of line with the panels of its column.
    constexpr float EASE = 8.0f;
    // How far the board carries a panel's item from its rest before it is drawn wholly in the 4:3 middle: less than
    // Mario Party 2's shortest carry to or from over the character, 61 pixels (the upper left panel's, as an item is
    // put back), so the item and its hand are there at its 4:3 place over the character. A short carry, 32, stops part
    // way.
    constexpr float CARRY = 48.0f;
    // How tall a panel is, from its place: Mario Party 3's, whose items rest 14 to 24 pixels below it.
    constexpr float PANEL_H = 40.0f;
    // How far out of a panel's box an item is still drawn with it: Mario Party 3 carries an item given away 6 pixels out
    // of its panel, and every item it carries over a character or its Barter Box 32 or more.
    constexpr float NEAR = 16.0f;
    // How far off the line of its carry an item's place is still on it: the board moves it by whole pixels.
    constexpr float OFF_LINE = 2.0f;
    // How many of the items the board has moved a panel keeps: Mario Party 3's Barter Box flies three at once.
    constexpr int MOVED = 3;
    // How many groups drawn at a side are kept: a minigame's corner HUD has twenty, five sprites for each player, and
    // Mario Party 3's Water Whirled fifty-six, each player's lap panel a box, a face, three sprites, the group of its
    // lap count and its four lap dots of two sprites each.
    constexpr int SIDES = 64;
    // Mario Party's basic sprites (the decompilation's esprite, D_800ED60C): 0x24 bytes each, with the index of its
    // group in the sprite manager's table an s16 at 4 and its x an s16 at 0x0A.
    constexpr int BASIC_SIZE = 0x24;
    constexpr int BASIC_GROUP = 0x04;
    constexpr int BASIC_X = 0x0A;
    // A sprite of Mario Party's sprite manager: its x and y, s16s at 4 and 6, its scale across, a float at 0x14, and its
    // picture's data (the frames its hook reads its width from), a pointer at 0x4C.
    constexpr int SPRITE_X = 0x04;
    constexpr int SPRITE_Y = 0x06;
    constexpr int SPRITE_SCALE_X = 0x14;
    constexpr int SPRITE_DATA = 0x4C;
    // The left and right of the box a sprite with the first of its two crop bits is drawn in, s16s at 0x38 and 0x3C.
    constexpr int SPRITE_BOX_LEFT = 0x38;
    constexpr int SPRITE_BOX_RIGHT = 0x3C;
    // A sprite of Mario Party 2's sprite manager (mp_hud_bar_float): its x and y, floats at 4 and 8, its centre, its
    // scale across, a float at 0x18, and its picture's data, a pointer at 0x84.
    constexpr int FLOAT_SPRITE_X = 0x04;
    constexpr int FLOAT_SPRITE_Y = 0x08;
    constexpr int FLOAT_SPRITE_SCALE_X = 0x18;
    constexpr int FLOAT_SPRITE_DATA = 0x84;
    // How many of a bar's pieces are kept: Bobsled Run's has two, its tiles and its finish post (Mario Party 2's, its
    // tiles and its finish line).
    constexpr int BAR_PIECES = 4;
    // How many sprites that go with another over the bar are kept: Bobsled Run and Sky Pilots have four, two heads for
    // each of two teams.
    constexpr int BAR_FOLLOWS = 8;
    // How far in from the screen's left edge a piece of the bar may start and still be drawn from it: a tile's width.
    constexpr int BAR_GAP = 16;

    enum class Corner {
        // Its place the next time it is drawn.
        Next,
        // Where it first stops on the screen.
        Stop,
        Known,
    };

    // The straight line the board moves something in, from and to which place.
    struct Line {
        float from_x, from_y, to_x, to_y;
    };

    // An item the board has moved, 0 for none, where its group keeps its place, and the line of its last carry.
    struct Moved {
        gpr sprite;
        gpr place;
        bool carried;
        Line line;
    };

    struct Panel {
        gpr group;
        int32_t members;
        // Where the board keeps its place, x and y.
        gpr place;
        // The side its place is on: -1 left, 1 right, 0 the middle third.
        int side;
        Corner corner;
        float corner_x, corner_y;
        // Its place when its first sprite was last drawn, once a frame, the line of its last slide, and how far it was
        // last eased in.
        float last_x, last_y;
        // Its place in the last game frame any of its sprites was drawn, and whether its sprites' tiles are turned
        // (panel_key).
        float leapt_x, leapt_y;
        bool leapt_flipped;
        Line slide;
        float in;
        // The group of the hand that carries its item, 0 for none, and the item's sprite, 0 until the board first
        // carries it, with where the group keeps its place and its place at rest, and the item's alignment's fraction of
        // the window when it was last drawn where a game's hook said (NAN until then), with how far it was drawn from
        // its place.
        gpr hand;
        gpr item;
        gpr item_place;
        float rest_x, rest_y;
        float item_fraction;
        float item_off_x, item_off_y;
        // The last MOVED items the board has moved, and how far the next one it moves is carried (mp_hud_item_carry).
        Moved moved[MOVED];
        int moved_next;
        bool carry_next;
        float carry_x, carry_y;
    };

    Panel panels[PANELS];
    // The groups drawn at a side of the window (mp_hud_side_sprites), 0 for none, with that side: -1 left, 1 right,
    // and the one member drawn there (mp_hud_side_member), -1 for all of them.
    struct Side {
        gpr group;
        int member;
        int side;
    };
    Side sides[SIDES];
    int32_t side_members = 0;
    int sides_next = 0;
    // The groups drawn over a piece of a split screen (mp_hud_split_group), 0 for none, with the x of that piece's
    // middle on the screen, and the one member over it (mp_hud_split_member), -1 for all of them.
    struct Split {
        gpr group;
        int32_t member;
        float middle;
    };
    Split splits[SIDES];
    int32_t split_members = 0;
    int splits_next = 0;
    // The groups that slide in from past the screen's edge (mp_hud_slide_group), 0 for none, with the x they rest at, and
    // the address of the x the whole group is at (mp_hud_slide_group_at), 0 where each sprite goes by its own.
    struct Slide {
        gpr group;
        float rest;
        gpr place;
    };
    Slide slides[SLIDES];
    int32_t slide_members = 0;
    int slides_next = 0;
    // A bar across the screen (mp_hud_bar): its pieces' groups, 0 for none, and their pictures' data, and the rows of the
    // screen over it, from bar_top up to bar_bottom.
    struct BarPiece {
        gpr group;
        gpr data;
    };
    BarPiece bar[BAR_PIECES];
    int32_t bar_top = 0, bar_bottom = 0;
    // Whether the bar's game's sprites are Mario Party 2's (mp_hud_bar_float), x and y floats from their centre.
    bool bar_float = false;
    // The groups over the bar that go with another (mp_hud_bar_follow), 0 for none, and the group each goes with, and
    // their members' offset in a group.
    struct BarFollow {
        gpr group;
        gpr lead;
    };
    BarFollow bar_follows[BAR_FOLLOWS];
    int32_t bar_members = 0;
    // The messages' groups, 0 for none, and their members' offset in a group.
    gpr messages[MESSAGES];
    int32_t message_members = 0;
    int messages_next = 0;
    // Whether the sprite being drawn reaches past 4:3 (a message's, or one in the 4:3 middle), in a picture wider than
    // 4:3, how far the window reaches past 4:3 on each side, in the screen's pixels, and where its x is if
    // mp_hud_sprite_reach moved it that far (0 for not), and the word there before mp_hud_sprite_reach_float moved a
    // float x (put back as it was, not less as far, which a float's rounding could leave a little off).
    bool sprite_reaching = false;
    int32_t sprite_reach = 0;
    // How much further right than the game puts it the sprite being drawn is drawn, in quarter pixels (left less than 0):
    // a sliding group's (mp_hud_slide_group), else 0.
    int32_t sprite_out = 0;
    gpr sprite_moved = 0;
    bool sprite_moved_float = false;
    uint32_t sprite_moved_word = 0;
    // A sprite in the 4:3 middle (not a message's letter) whose reach waits on its x, from mp_hud_sprite_reach, and how
    // wide the sprite being drawn is, 0 for not said: it reaches only if it reaches past 4:3's edges. A sprite reaching
    // adds up to 16 commands to the game's display list, which the game sizes for its own (Mario Party's boards 4,096
    // commands, 32 KB): every sprite in the middle reaching ran it past its end into the game's heap, which crashed the
    // game as a board's minigame roulette came up in a window wider than 4:3.
    bool sprite_reach_pending = false;
    float sprite_reach_width = 0.0f;
    // How tall it is (0 for a game whose hook doesn't say), for the size of a zoomed one's picture (cut_past_edges).
    float sprite_drawn_height = 0.0f;
    // A sprite mp_hud_sprite_lift or mp_hud_sprite_lift_float moved down so the game draws it whole: where its y is (0
    // for none), whether that is a float rather than an s16, and what was there before.
    gpr sprite_lifted = 0;
    bool sprite_lifted_float = false;
    uint32_t sprite_lifted_word = 0;
    // The sprites (by address) that reached past 4:3's edges the last time they were drawn: one reaches once more after
    // it is back inside, since RT64 draws the frames between two game frames under the later one's scissor, and a
    // sprite crossing 4:3's edge back in between them, past it in the earlier, was cut off at 4:3's edge in those
    // frames (Mini-Game Land's apples, as the camera turns between its trees).
    std::unordered_set<gpr> sprite_drawn_past;
    // The sprites (by address) mp_hud_sprite_unpair_moved marked that reached past 4:3's edges since the sprite manager
    // started again, up to REACH_KEPT_MOST: each keeps reaching wherever it is, as long as it is marked. A reaching
    // sprite's rectangles are drawn sprite_reach right of where the game puts them and aligned back as far, and RT64
    // pairs a rectangle by where the game drew it, so a sprite that stopped reaching as it came in leapt back that far
    // (117 pixels in a 16:9 window), farther than RT64 pairs a sprite of its size with itself, and was drawn unpaired,
    // where the game put it, in that game frame's first pictures. Mario Party 2's cloud signs that ask how many will
    // play slide in from past the left edge, each icon on a sign stopping reaching in its own game frame, and in the
    // frames between the game frame some icons stopped and the next, they stood an icon's width right of their place on
    // the sign, then less (#400 in that game). The signs slide out past the right edge, each icon starting to reach in
    // its own game frame.
    std::unordered_set<gpr> sprite_reach_kept;
    // The player whose hand the game read last, until it sets the hand's group's picture: -1 for none.
    int hand_read = -1;
    // A sprite a game's patch places between whole pixels, from recomp_hud_sprite_nudge: how many quarter pixels right
    // of its whole-pixel x its texels are drawn, whether it jumped since it was last drawn, and whether its tiles are
    // unpaired (unpair_tile; 0 or 1, the other each time it jumps); and, from recomp_hud_sprite_trail, how many pixels
    // aside of where it jumped to it is drawn once more as it was, and whether it is, the time it jumps.
    struct Nudge {
        int32_t quarters;
        bool fresh;
        uint32_t unpaired;
        int32_t trail;
        bool trailing;
    };

    // By the sprite's address.
    std::unordered_map<gpr, Nudge> nudges;
    // A sprite placed between whole pixels, from recomp_hud_sprite_lower or mp_hud_sprite_fraction: how many quarter
    // pixels right of its whole-pixel x and below its whole-pixel y its texture rectangles are drawn the next time it
    // is, by its address.
    struct Lower {
        int32_t right = 0;
        int32_t down = 0;
    };
    std::unordered_map<gpr, Lower> lowered;
    // A sprite mp_hud_sprite_fraction or mp_hud_sprite_strip saw, by its address: its edges the last time (left, top,
    // and for mp_hud_sprite_strip right and its first strip's bottom), how many of its draws since then it stood still
    // in, and whether the last of them was drawn between whole pixels. Whether the sprite being drawn glides, so they
    // place it, and whether one has seen it in this draw.
    struct Glide {
        float edges[4] = {};
        int32_t still = 0;
        bool between = false;
    };
    std::unordered_map<gpr, Glide> glides;
    bool sprite_gliding = false;
    bool sprite_placed = false;
    // The float left and right edges of the sprite being drawn's texture rectangles, from mp_hud_sprite_across: NaN for
    // none.
    float sprite_across[2] = {NAN, NAN};
    // A sprite a game's patch zooms with the picture behind it, from recomp_hud_sprite_zoom: its zoom, by its address.
    std::unordered_map<gpr, float> zooms;
    // The widest a scene zoomed whole is zoomed out to (recomp_hud_scene_zoom), 0 for none.
    float scene_widest = 0.0f;
    // How wide the pattern is that repeats across the sides of the picture of a scene zoomed whole, in quarter pixels
    // of the 4:3 screen (recomp_hud_scene_pattern), 0 for none.
    int32_t scene_pattern = 0;
    // The line of the 4:3 screen a scene zoomed whole is zoomed about, in quarter pixels (recomp_hud_scene_centre): the
    // screen's middle unless a game's patch says another.
    int32_t scene_centre = SCREEN_H * 2;
    // Whether a scene zoomed whole is zoomed in pieces, each about the middle of its scissor's rows
    // (recomp_hud_scene_pieces).
    bool scene_pieces = false;
    // Whether the players' panels are kept at the window's sides wherever the game moves them
    // (recomp_hud_panels_kept).
    bool panels_kept = false;
    // In a scene zoomed in pieces, the quarter pixels its sprites outside the zoom are drawn lower than the game puts
    // them (piece_shift, from the tallest piece of the last span zoomed), and the y of the one drawn lower, a float, and
    // its word as the game had it, put back at its end (mp_hud_sprite_piece_float).
    int32_t piece_shift_now = 0;
    gpr piece_y_field = 0;
    uint32_t piece_y_kept = 0;
    // From recomp_hud_scene_sides: whether the pattern's copies alternate mirrored, the first row of a floor under it
    // (0 for none), the address of the floor's table of rows, and that of the lists its pieces are drawn in, and the
    // one of those lists drawn in last.
    bool scene_mirror = false;
    int32_t scene_floor_top = 0;
    gpr scene_floor_rows = 0;
    gpr scene_floor_lists = 0;
    int32_t scene_floor_list = 0;
    // From recomp_hud_scene_patches: the table of the scene's patches, how many it has (0 for none), the lists they are
    // drawn in and how many commands each of those holds, and the one of them drawn in last.
    gpr scene_patches = 0;
    int32_t scene_patch_count = 0;
    gpr scene_patch_lists = 0;
    int32_t scene_patch_commands = 0;
    int32_t scene_patch_list = 0;
    // From recomp_hud_scene_soft_patches: the table of the scene's soft patches, how many it has (0 for none), and how
    // many rows the picture they are pieces of has.
    gpr scene_soft = 0;
    int32_t scene_soft_count = 0;
    float scene_soft_rows = 0.0f;
    // From recomp_hud_scene_shade: how many pixels of the 4:3 screen past its sides the shade is darkest, and how dark
    // that is (0 for no shade, 1 for black).
    float scene_shade_width = 0.0f, scene_shade_dark = 0.0f;
    // The widest a shade gets darker over, a column a pixel (draw_shade).
    constexpr float SHADE_MOST = 128.0f;
    // From mp_hud_patches_picture, for the next picture drawn: the rows its patches name it by (0 for as many as it is
    // drawn in), where its pixel 0, 0 is on the 4:3 screen, and its scale.
    float patched_rows = 0.0f, patched_x = 0.0f, patched_y = 0.0f, patched_scale = 1.0f;
    // Whether the next sprite is drawn behind the 3D, from mp_hud_sprite_behind.
    bool sprite_behind = false;
    // Whether the next sprite is HUD kept at 4:3 though it is as wide as the screen, from mp_hud_sprite_held.
    bool sprite_held = false;
    // The zoom of the sprite being drawn, from mp_hud_sprite_start to its end: 0 for none.
    float sprite_zoom = 0.0f;
    // A zoomed sprite drawn in triangles, zoomed in its own fields (mp_hud_sprite_zoom_fields): the address of its x,
    // and its x, y and scales as the game had them, put back at its end. 0 for none.
    gpr sprite_fields = 0;
    gpr sprite_fields_scale = 0;
    uint32_t sprite_fields_kept[4] = {};
    // Whether mp_hud_sprite_unpair_moved marked the next sprite mp_hud_sprite_start starts, and whether it marked the
    // one being drawn, for mp_hud_sprite_end.
    bool sprite_unpair_moved = false;
    bool sprite_unpairing = false;
    // A sprite mp_hud_sprite_unpair_moved marked, by its address: the box around its texture rectangles the last time
    // own_sprite saw it (left, top, right, bottom, in quarter pixels), and its pairing (1 to PAIRINGS - 1). The step of
    // the last sprite own_sprite saw, and whether it kept its pairing.
    struct Owned {
        int32_t box[4] = {};
        int32_t step[2] = {};
        uint32_t pairing = 0;
    };
    std::unordered_map<gpr, Owned> own_sprites;
    int32_t own_lead[2] = {};
    bool own_led = false;
    // The row each list's cursor was on the last time mp_hud_cursor_at saw it, by the caller's key; whether the sprites
    // drawn now have their tiles turned, those drawn since (the first drawn a second time ends the game frame), and
    // whether the sprite being drawn is one, for mp_hud_sprite_end. And whether this game frame's leapt sprites are
    // turned, whether the frame before's were, whether a cursor leapt in this one, and whether a sprite was drawn since
    // the last call (the next call is the next game frame's).
    std::unordered_map<gpr, int32_t> cursor_rows;
    bool leap_unpairing = false;
    std::unordered_set<gpr> leap_seen;
    bool sprite_leapt = false;
    bool leap_flipped = false;
    bool leap_was = false;
    bool leap_turned = false;
    bool leap_drawn = true;
    // For a panel's sprite being drawn, the bits of its tiles' pair key that are turned (panel_key), or 0.
    uint32_t sprite_panel_key = 0;
    // A sprite drawn through a matrix (turned or flipped), grouped under an ID of its own by its address (see the
    // header): the IDs start at TURNED_ID_BASE, the sprite's address in words in the low TURNED_ADDRESS_BITS, and a
    // generation above it, a new one each time the sprite is drawn at least TURNED_JUMP pixels from where it was drawn
    // last. Where each was drawn last and its generation, by its address; whether the sprite being drawn is grouped,
    // and where it is.
    constexpr uint32_t TURNED_ID_BASE = 0x04000000;
    constexpr int TURNED_ADDRESS_BITS = 21;
    constexpr uint32_t TURNED_GENERATIONS = 31;
    constexpr float TURNED_JUMP = 16.0f;
    // gbi.h's G_MTX_MODELVIEW, for a group of the modelview.
    constexpr uint32_t TURNED_MODELVIEW = 0;
    struct Turned {
        float x;
        float y;
        uint32_t generation;
    };
    std::unordered_map<gpr, Turned> turned_sprites;
    bool sprite_turned = false;
    gpr turned_sprite = 0;
    float turned_x = 0.0f;
    float turned_y = 0.0f;
    // Whether the sprite being drawn started an alignment, and how far that moves its rectangles, in the screen's pixels.
    bool sprite_aligned = false;
    float sprite_shift = 0.0f;
    // For a panel's, the alignment it started: where its gEXSetRectAlign is in the display list, its origin and its
    // offset (reach_align writes it again for one mp_hud_sprite_reach moves).
    gpr sprite_align = 0;
    uint16_t sprite_origin = 0;
    int32_t sprite_offset = 0;
    // How wide the next sprite is on the screen, from mp_hud_sprite_width, and whether the one being drawn is a picture
    // as wide as the screen, with an aspect of its own until its end.
    float sprite_width = 0.0f;
    // The next sprite's scale across, from mp_hud_sprite_scale: 0 where a game's hook doesn't say.
    float sprite_scale = 0.0f;
    bool sprite_picture = false;
    // Whether the one being drawn is drawn larger than its picture and as wide as the screen, kept to 4:3 until its end.
    bool sprite_enlarged = false;
    // Whether a picture a game draws in its own code, from mp_hud_picture_start, is kept to 4:3 until its end.
    bool own_picture = false;
    // Whether the one being drawn is a piece of the bar, stretched as a picture under a scissor of the whole window.
    bool sprite_bar = false;
    // A piece of the bar drawn from the screen's left edge, or to its right (mp_hud_bar_float): the sprite, 0 for none,
    // and the x (an s16, or a float's word) and scale it had.
    gpr bar_moved = 0;
    uint32_t bar_x = 0;
    uint32_t bar_scale = 0;
    // Where the next sprite is on the screen, from mp_hud_sprite_at, and whether a game's hook said.
    float sprite_x = 0.0f, sprite_y = 0.0f;
    bool sprite_at = false;
    // The box the next sprite is drawn in, from mp_hud_sprite_box, whether a game's hook said, and whether the one being
    // drawn is drawn in one (so mp_hud_sprite_reach doesn't move it).
    float box_left = 0.0f, box_right = 0.0f;
    bool sprite_box = false;
    bool sprite_boxed = false;
    // A boxed picture drawn through a matrix, widened until its end (widen_picture): the sprite, 0 for none, and the
    // x and box it had.
    gpr picture_widened = 0;
    int16_t picture_x = 0;
    int16_t picture_box_left = 0;
    int16_t picture_box_right = 0;
    // How tall the next sprite is on the screen, from mp_hud_sprite_height (0 for a game whose hook doesn't say).
    float sprite_height = 0.0f;
    // The sprite manager's table of groups' addresses, from mp_hud_sprite_groups (0 for a game whose hook doesn't say),
    // how many it holds and its groups' members' offset.
    gpr group_table = 0;
    int32_t group_slots = 0;
    int32_t group_members = 0;
    // The texels of the next sprite's frame and how many bytes of them to look at, from mp_hud_sprite_texels (0 for a
    // game whose hook doesn't say).
    gpr sprite_texels = 0;
    int32_t sprite_texel_bytes = 0;
    // A picture of one colour, a window's tint, stretched over the window: the sprite (0 for none), and where on the
    // screen the game last drew it, from left to right (none of it where they are equal), and whether that moved from
    // where it drew it the time before.
    struct Tint {
        gpr sprite = 0;
        float left = 0.0f;
        float right = 0.0f;
        bool moved = false;
    };
    // A window: the group that drew a tint (0 for none), and its tints. And whether its other sprites have their tiles
    // turned (unpair_stepped), and the game frame (tints_frame) that was last turned in.
    struct Window {
        gpr group = 0;
        Tint tints[TINTS];
        bool stepped_flipped = false;
        uint32_t stepped_frame = 0;
    };
    Window windows[WINDOWS];
    int windows_next = 0;
    // The tint being drawn, 0 for none, and whether the sprite being drawn is a window's, cut to its tints, and whether
    // it is unpaired from the frame before as its window's tint moved (unpair_stepped).
    gpr picture_tint = 0;
    bool sprite_clipped = false;
    bool sprite_stepped = false;
    bool sprite_step_moved = false;
    // The tints drawn this game frame, whether this frame's have their tiles turned (unpair_tint), and a count
    // of game frames tints were drawn in, from the first.
    std::unordered_set<gpr> tints_seen;
    bool tints_flipped = false;
    uint32_t tints_frame = 0;
    // The widest the picture is drawn, 0 for the window's width, and whether that is 4:3.
    float picture_widest = 0.0f;
    bool picture_4x3 = false;
    // Whether the minigame draws its pictures as wide as the screen in front of its scene (recomp_hud_front_pictures),
    // and whether the sprite being drawn is such a picture, at the screen's aspect with its edges carried to the
    // window's (mp_hud_sprite_end).
    bool front_pictures = false;
    bool sprite_front = false;
    // What a 4:3 picture has at the window's sides (recomp_hud_picture_sides), and whether the sprite being drawn is a
    // picture as wide as the screen whose edges are carried to them (mp_hud_sprite_end).
    constexpr int32_t SIDES_BLACK = 0;
    constexpr int32_t SIDES_CARRIED = 1;
    constexpr int32_t SIDES_FILLED = 2;
    int32_t picture_sides = SIDES_BLACK;
    bool sprite_sides = false;

    // What outlives a frame: the scene's settings, and what the game told of its groups and sprites.
    mp_rewind::Keep keep(
        panels, sides, side_members, sides_next, splits, split_members, splits_next, slides, slide_members, slides_next,
        bar, bar_top, bar_bottom, bar_float, bar_follows, bar_members,
        messages, message_members, messages_next, windows, windows_next, hand_read, picture_tint,
        sprite_drawn_past, sprite_reach_kept, nudges, lowered, zooms,
        picture_widest, picture_4x3, picture_sides, front_pictures, panels_kept,
        scene_widest, scene_pattern, scene_centre, scene_pieces, piece_shift_now,
        scene_mirror, scene_floor_top, scene_floor_rows, scene_floor_lists,
        scene_patches, scene_patch_count, scene_patch_lists, scene_patch_commands, scene_soft,
        scene_soft_count, scene_soft_rows, scene_shade_width, scene_shade_dark);

    float mem_f32(uint8_t* rdram, gpr address) {
        uint32_t bits = (uint32_t)MEM_W(0, address);
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    // How much of line something at x, y has gone, 0 to 1, or less than 0 where it is not on it.
    float gone_along(const Line& line, float x, float y) {
        float way_x = line.to_x - line.from_x;
        float way_y = line.to_y - line.from_y;
        float way = way_x * way_x + way_y * way_y;
        if (!(way > 0.0f)) {
            return -1.0f;
        }
        float gone = ((x - line.from_x) * way_x + (y - line.from_y) * way_y) / way;
        gone = std::fmin(std::fmax(gone, 0.0f), 1.0f);
        float off_x = x - (line.from_x + way_x * gone);
        float off_y = y - (line.from_y + way_y * gone);
        return (off_x * off_x + off_y * off_y <= OFF_LINE * OFF_LINE) ? gone : -1.0f;
    }

    // How far panel at rest at x, y is from the window's edge toward the 4:3 middle, 0 to 1, by how far that is from its
    // corner.
    float out_of_corner(const Panel& panel, float x, float y) {
        float in = std::fmax((panel.corner_x - x) * panel.side, 0.0f);
        float down = y - panel.corner_y;
        return std::fmin(std::sqrt(in * in + down * down) / EASE, 1.0f);
    }

    // How far panel is from the window's edge toward the 4:3 middle, 0 to 1: on its slide, evenly from its start's to
    // its end's. And its corner found as Corner says.
    float eased_in(uint8_t* rdram, Panel& panel, gpr sprite) {
        gpr first = (gpr)(int32_t)MEM_W(panel.members, panel.group);
        float x = mem_f32(rdram, panel.place);
        float y = mem_f32(rdram, panel.place + 4);
        // Where the board slides it to, in the two floats after its place: a slide starts where it was last drawn.
        float to_x = mem_f32(rdram, panel.place + 8);
        float to_y = mem_f32(rdram, panel.place + 12);
        if ((to_x != panel.slide.to_x) || (to_y != panel.slide.to_y)) {
            bool drawn = !std::isnan(panel.last_x);
            panel.slide = Line{ drawn ? panel.last_x : x, drawn ? panel.last_y : y, to_x, to_y };
        }
        bool stopped = (sprite == first) && (x == panel.last_x) && (y == panel.last_y);
        if ((panel.corner == Corner::Next) || ((panel.corner == Corner::Stop) && stopped && (x >= 0) && (x <= SCREEN_W))) {
            panel.corner = Corner::Known;
            panel.corner_x = x;
            panel.corner_y = y;
        }
        if (sprite == first) {
            panel.last_x = x;
            panel.last_y = y;
        }
        if ((panel.corner != Corner::Known) || panels_kept) {
            return 0.0f;
        }
        float gone = gone_along(panel.slide, x, y);
        if (gone < 0.0f) {
            return out_of_corner(panel, x, y);
        }
        float from = out_of_corner(panel, panel.slide.from_x, panel.slide.from_y);
        return from + (out_of_corner(panel, to_x, to_y) - from) * gone;
    }

    // This sprite's number among the members of the sprite group at group, their addresses at members bytes into it, or
    // -1 for none of them.
    int member_of(uint8_t* rdram, gpr group, int32_t members, gpr sprite) {
        uint16_t count = MEM_HU(GROUP_COUNT, group);
        for (uint16_t m = 0; m < count; m++) {
            if ((gpr)(int32_t)MEM_W(members + m * 4, group) == sprite) {
                return m;
            }
        }
        return -1;
    }

    // Whether the sprite group at group, its members' addresses at members bytes into it, has this sprite as a member.
    bool has_member(uint8_t* rdram, gpr group, int32_t members, gpr sprite) {
        return member_of(rdram, group, members, sprite) >= 0;
    }

    // A panel's bits of a tile's pair key (below, KEY_TURNED and its kin): its sprite's number, of two bits from
    // KEY_MEMBER, its player's, of two from KEY_PLAYER, and whether it leapt.
    constexpr uint32_t KEY_MEMBER = 1u << 27;
    constexpr uint32_t KEY_PLAYER = 1u << 29;
    constexpr uint32_t KEY_PANEL = 1u << 31;
    static_assert(PANELS <= 4);

    // The bits of the pair key that the tiles of sprite, one of panel's drawn now, have turned: its player's
    // (KEY_PLAYER), so RT64 pairs none of them with another panel's; its number among the panel's members, by its last
    // two bits (KEY_MEMBER), so none with the panel's others; and KEY_PANEL, the other way from the last game frame's in
    // one its place moved more than PANEL_LEAP in, so RT64 pairs none of them at all and draws the whole panel where the
    // game put it. Mario Party 3's leave at about 100 pixels a game frame once VS is up: RT64 paired a panel's face and
    // back with their own of the frame before but not its digits, too small to be the same ones moved that far, and in
    // the frames between the digits were ahead of their panel, at the window's edge. Mario Party's, dropping out faster
    // and faster, had an X ahead of its number and a digit missing at under 32. The slides that glide are slower: Mario
    // Party 3's come in at 13 and gather at 7. By its place, the same for all its sprites in a game frame, whichever is
    // drawn first.
    // The number, since a panel draws the same X before its stars and its coins, and often a digit twice, and RT64 pairs
    // one of several that look alike only within its longer side, with the nearest, while it pairs one alone of its look
    // up to four times that far. As Mario Party 3's panels changed places before a 2 vs 2 game, at up to 16 pixels a
    // game frame, in the frames between a panel going down had both X's half a row below their numbers, each paired with
    // the other row's, 16 pixels away, and one going across had its X's and its two 1s, unpaired, ahead of the rest of
    // it. In Mario Party 2 and 3 the digits and X's are five members in a row, so only the first and the last of those share
    // a number.
    uint32_t panel_key(uint8_t* rdram, Panel& panel, gpr sprite) {
        constexpr float PANEL_LEAP = 16.0f;
        float x = mem_f32(rdram, panel.place);
        float y = mem_f32(rdram, panel.place + 4);
        // Not so from a place not known yet (NAN).
        if ((std::fabs(x - panel.leapt_x) > PANEL_LEAP) || (std::fabs(y - panel.leapt_y) > PANEL_LEAP)) {
            panel.leapt_flipped = !panel.leapt_flipped;
        }
        panel.leapt_x = x;
        panel.leapt_y = y;
        uint32_t member = (uint32_t)std::max(member_of(rdram, panel.group, panel.members, sprite), 0);
        return (uint32_t)(&panel - panels) * KEY_PLAYER | (member % 4) * KEY_MEMBER | (panel.leapt_flipped ? KEY_PANEL : 0);
    }

    // The alignment's fraction of the window for panel eased in this far: from its edge (0 or 1) to the middle (half).
    float panel_fraction(const Panel& panel, float in) {
        return 0.5f + panel.side * 0.5f * (1.0f - in);
    }

    // How much of panel is past 4:3's edge at its side, 0 to 1.
    float panel_left(uint8_t* rdram, const Panel& panel) {
        constexpr float WIDE = PANEL_HALF * 2.0f;
        float x = mem_f32(rdram, panel.place);
        float past = (panel.side < 0) ? -x : (panel.side > 0) ? (x + WIDE - SCREEN_W) : 0.0f;
        return std::fmin(std::fmax(past / WIDE, 0.0f), 1.0f);
    }

    // The alignment's fraction of the window for an item at rest at x, y on the screen: the fraction of the panel whose
    // box it is nearest, if it is within NEAR of it, or the middle.
    float item_fraction(uint8_t* rdram, float x, float y) {
        float nearest = NEAR;
        float fraction = 0.5f;
        for (const Panel& panel : panels) {
            if (panel.group == 0) {
                continue;
            }
            float left = mem_f32(rdram, panel.place);
            float top = mem_f32(rdram, panel.place + 4);
            float out_x = std::fmax(std::fmax(left - x, x - (left + PANEL_HALF * 2)), 0.0f);
            float out_y = std::fmax(std::fmax(top - y, y - (top + PANEL_H)), 0.0f);
            float out = std::sqrt(out_x * out_x + out_y * out_y);
            if (out < nearest) {
                nearest = out;
                fraction = panel_fraction(panel, panel.in);
            }
        }
        return fraction;
    }

    Moved* moved_item(Panel& panel, gpr sprite) {
        for (Moved& item : panel.moved) {
            if ((sprite != 0) && (item.sprite == sprite)) {
                return &item;
            }
        }
        return nullptr;
    }

    // How much of its carry an item at x, y (as its group keeps its place) has gone, 0 to 1, or less than 0 where it is
    // on none.
    float carry_gone(const Moved& item, float x, float y) {
        return item.carried ? gone_along(item.line, x, y) : -1.0f;
    }

    // The alignment's fraction of the window for an item the board has moved, at x, y as its group keeps its place and
    // drawn off_x, off_y from there: on its carry, as much of the way from its start's to its end's as it has gone.
    float moved_fraction(uint8_t* rdram, const Moved& item, float x, float y, float off_x, float off_y) {
        float gone = carry_gone(item, x, y);
        if (gone < 0.0f) {
            return item_fraction(rdram, x + off_x, y + off_y);
        }
        float from = item_fraction(rdram, item.line.from_x + off_x, item.line.from_y + off_y);
        float to = item_fraction(rdram, item.line.to_x + off_x, item.line.to_y + off_y);
        return from + (to - from) * gone;
    }

    // How far an item at x, y is toward the 4:3 middle, 0 to 1, by how far that is from its rest in panel.
    float out_of_rest(const Panel& panel, float x, float y) {
        x -= panel.rest_x;
        y -= panel.rest_y;
        return std::fmin(std::sqrt(x * x + y * y) / CARRY, 1.0f);
    }

    // How far panel's item is carried toward the 4:3 middle, 0 to 1: on its carry, evenly from its start's to its end's.
    float carried(uint8_t* rdram, Panel& panel) {
        if (panel.item == 0) {
            return 0.0f;
        }
        float x = mem_f32(rdram, panel.item_place);
        float y = mem_f32(rdram, panel.item_place + 4);
        const Moved* item = moved_item(panel, panel.item);
        float gone = (item != nullptr) ? carry_gone(*item, x, y) : -1.0f;
        if (gone < 0.0f) {
            return out_of_rest(panel, x, y);
        }
        float from = out_of_rest(panel, item->line.from_x, item->line.from_y);
        return from + (out_of_rest(panel, item->line.to_x, item->line.to_y) - from) * gone;
    }

    void forget_items(Panel& panel) {
        panel.item = 0;
        panel.item_fraction = NAN;
        panel.carry_next = false;
        std::memset(panel.moved, 0, sizeof(panel.moved));
    }

    // Whether one of the messages' groups has this sprite as a member.
    bool is_message(uint8_t* rdram, gpr sprite) {
        for (gpr group : messages) {
            if ((group != 0) && has_member(rdram, group, message_members, sprite)) {
                return true;
            }
        }
        return false;
    }

    // The group in the sprite manager's table (mp_hud_sprite_groups) that has this sprite as a member, 0 for none.
    gpr group_of(uint8_t* rdram, gpr sprite) {
        for (int32_t i = 0; i < group_slots; i++) {
            gpr group = (gpr)(int32_t)MEM_W(i * 4, group_table);
            uint32_t address = (uint32_t)group;
            if ((address < 0x80000000u) || (address >= 0x80800000u) || (MEM_HU(GROUP_COUNT, group) > GROUP_MOST)) {
                continue;
            }
            if (has_member(rdram, group, group_members, sprite)) {
                return group;
            }
        }
        return 0;
    }

    // Where on the screen the display list from start up to end draws texture rectangles (gSPTextureRectangle or its
    // flipped kin), from the left edge of the leftmost to the right edge of the rightmost, within x 0 to 320: none of it
    // (left and right equal) for none there. The sprite manager drops one wholly past the screen's left edge, but draws
    // one from its right edge on (Mario Party's page parked at x 320). A span too long to look through is the screen.
    void drawn_across(uint8_t* rdram, gpr start, gpr end, float& left, float& right) {
        if ((start == 0) || (end <= start) || ((end - start) / 8 > 4096)) {
            left = 0.0f;
            right = SCREEN_W;
            return;
        }
        uint32_t from = (uint32_t)SCREEN_W * 4;
        uint32_t to = 0;
        for (gpr at = start; at + 8 <= end; at += 8) {
            uint32_t w0 = (uint32_t)MEM_W(0, at);
            uint32_t op = w0 >> 24;
            if ((op != 0xE4) && (op != 0xE5)) {
                continue;
            }
            // Its right edge in the first word, its left in the second, each 10.2 from bit 12.
            from = std::min(from, ((uint32_t)MEM_W(4, at) >> 12) & 0xFFF);
            to = std::max(to, (w0 >> 12) & 0xFFF);
        }
        to = std::min(to, (uint32_t)SCREEN_W * 4);
        left = from / 4.0f;
        right = std::max(to, from) / 4.0f;
    }

    // Whether bytes of texels at texels are all the same and not 0 (a picture of one colour), up to 128 KB of them.
    bool one_colour(uint8_t* rdram, gpr texels, int32_t bytes) {
        uint32_t address = (uint32_t)texels;
        if ((bytes < 4) || (bytes > 0x20000) || ((address & 3) != 0) || (address < 0x80000000u) ||
            (address + (uint32_t)bytes > 0x80800000u)) {
            return false;
        }
        uint32_t first = (uint32_t)MEM_W(0, texels);
        // And not 0: a picture all clear (a window's text layer's blank start) is no tint.
        if ((first == 0) || (((first ^ (first >> 8)) & 0xFFFFFF) != 0)) {
            return false;
        }
        for (int32_t i = 4; i + 4 <= bytes; i += 4) {
            if ((uint32_t)MEM_W(i, texels) != first) {
                return false;
            }
        }
        return true;
    }

    // The window that is this group, nullptr for none.
    Window* window_is(gpr group) {
        for (Window& window : windows) {
            if ((window.group != 0) && (window.group == group)) {
                return &window;
            }
        }
        return nullptr;
    }

    // The window this sprite is a member of, nullptr for none.
    Window* window_of(uint8_t* rdram, gpr sprite) {
        for (Window& window : windows) {
            if ((window.group != 0) && has_member(rdram, window.group, group_members, sprite)) {
                return &window;
            }
        }
        return nullptr;
    }

    // The group drew this tint: it is a window, with this tint among its own.
    void mark_window(gpr group, gpr tint) {
        Window* window = window_is(group);
        if (window == nullptr) {
            window = &windows[windows_next];
            windows_next = (windows_next + 1) % WINDOWS;
            *window = Window();
            window->group = group;
        }
        Tint* slot = nullptr;
        for (Tint& known : window->tints) {
            if (known.sprite == tint) {
                return;
            }
            if ((slot == nullptr) && (known.sprite == 0)) {
                slot = &known;
            }
        }
        if (slot == nullptr) {
            slot = &window->tints[0];
        }
        *slot = Tint();
        slot->sprite = tint;
    }

    // Where on the screen the window's tints were last drawn, all of them together, from left to right (none of it where
    // they are equal); false for a window none of whose tints has been drawn yet.
    bool tinted_across(const Window& window, float& left, float& right) {
        bool any = false;
        left = SCREEN_W;
        right = 0.0f;
        for (const Tint& tint : window.tints) {
            if (tint.sprite == 0) {
                continue;
            }
            any = true;
            if (tint.right > tint.left) {
                left = std::min(left, tint.left);
                right = std::max(right, tint.right);
            }
        }
        right = std::max(left, right);
        return any;
    }

    // Whether this sprite's group is drawn over a split screen's piece, as mp_hud_split_group set, with the x of that
    // piece's middle on the screen in middle.
    bool split_of(uint8_t* rdram, gpr sprite, float& middle) {
        for (const Split& known : splits) {
            if (known.group == 0) {
                continue;
            }
            bool over = (known.member < 0) ?
                has_member(rdram, known.group, split_members, sprite) :
                ((known.member < MEM_HU(GROUP_COUNT, known.group)) &&
                 ((gpr)(int32_t)MEM_W(split_members + known.member * 4, known.group) == sprite));
            if (over) {
                middle = known.middle;
                return true;
            }
        }
        return false;
    }

    // The side of the window this sprite's group, or this member of it, is drawn at, as mp_hud_side_sprites and
    // mp_hud_side_member set: -1 left, 1 right, 0 none.
    int side_of(uint8_t* rdram, gpr sprite) {
        for (const Side& known : sides) {
            if ((known.group != 0) &&
                ((known.member < 0) ? has_member(rdram, known.group, side_members, sprite) :
                 ((gpr)(int32_t)MEM_W(side_members + known.member * 4, known.group) == sprite))) {
                return known.side;
            }
        }
        return 0;
    }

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

    // A sprite zoomed in its own fields (mp_hud_sprite_zoom_fields) has them put back as the game had them: at its end,
    // and at the next sprite's start in case the game dropped it before its end.
    void put_back_fields(uint8_t* rdram) {
        if (piece_y_field != 0) {
            MEM_W(0, piece_y_field) = (int32_t)piece_y_kept;
            piece_y_field = 0;
        }
        if (sprite_fields == 0) {
            return;
        }
        const gpr places[4] = {sprite_fields, sprite_fields + 4, sprite_fields_scale, sprite_fields_scale + 4};
        for (int i = 0; i < 4; i++) {
            MEM_W(0, places[i]) = (int32_t)sprite_fields_kept[i];
        }
        sprite_fields = 0;
    }

    // How a sprite is drawn with the bar: as a Piece of it (drawn from one of its pieces' pictures), Over it (drawn with
    // its y on the bar's rows), or Off it, every sprite while there is no bar.
    enum class OnBar {
        Off,
        Piece,
        Over,
    };

    OnBar on_bar(uint8_t* rdram, gpr sprite) {
        bool any = false;
        gpr data = (gpr)(int32_t)MEM_W(bar_float ? FLOAT_SPRITE_DATA : SPRITE_DATA, sprite);
        for (const BarPiece& piece : bar) {
            if (piece.group == 0) {
                continue;
            }
            any = true;
            if (piece.data == data) {
                return OnBar::Piece;
            }
        }
        float y = bar_float ? word_float(MEM_W(FLOAT_SPRITE_Y, sprite)) : (float)(int16_t)MEM_H(SPRITE_Y, sprite);
        return (any && (y >= bar_top) && (y < bar_bottom)) ? OnBar::Over : OnBar::Off;
    }

    // A sprite's x for the bar: its left (an s16) in Mario Party's, its centre (a float) in Mario Party 2's.
    float bar_sprite_x(uint8_t* rdram, gpr sprite) {
        return bar_float ? word_float(MEM_W(FLOAT_SPRITE_X, sprite)) : (float)(int16_t)MEM_H(SPRITE_X, sprite);
    }

    // The sprite whose x a sprite over the bar is aligned by: the first of the group it goes with (mp_hud_bar_follow),
    // or itself.
    gpr bar_lead(uint8_t* rdram, gpr sprite) {
        for (const BarFollow& known : bar_follows) {
            if ((known.group != 0) && has_member(rdram, known.group, bar_members, sprite)) {
                return (gpr)(int32_t)MEM_W(bar_members, known.lead);
            }
        }
        return sprite;
    }

    // How far the picture reaches past 4:3 on each side, in the screen's pixels, rounded up: to the window's edges, or
    // to its own in a picture that stops short of them.
    int32_t reach_past_4x3() {
        float half = picture_short_half();
        float wide = (half > 0.0f) ? half * 2.0f : SCREEN_H * picture_aspect();
        int32_t reach = (int32_t)std::ceil((wide - SCREEN_W) / 2.0f);
        return std::min(std::max(reach, 0), REACH_MOST);
    }

    // How much further right than x, its middle, the sprite being drawn is drawn, in quarter pixels: 0 but for one of a
    // sliding group (mp_hud_slide_group), width wide on the screen, not at rest.
    int32_t slide_out(uint8_t* rdram, gpr sprite, float x, float width) {
        for (const Slide& known : slides) {
            if ((known.group == 0) || !has_member(rdram, known.group, slide_members, sprite)) {
                continue;
            }
            // How far it has to go, as a share of the way from wholly past the edge it comes from. A whole group's by the
            // group's x, and from the edge itself: by each sprite's own, a name's letters were drawn apart.
            const bool whole = (known.place != 0);
            const float left = (whole ? mem_f32(rdram, known.place) : x) - known.rest;
            const float way = ((left < 0.0f) ? known.rest : (SCREEN_W - known.rest)) + (whole ? 0.0f : width / 2.0f);
            return (way > 0.0f) ? (int32_t)std::lround(left / way * (float)reach_past_4x3() * 4.0f) : 0;
        }
        return 0;
    }

    // How far right of the x they are drawn at the rectangles of a sprite moved right by sprite_reach are to be, in
    // quarter pixels: as far back left, and out by sprite_out.
    int32_t reach_back() {
        return -sprite_reach * 4 + sprite_out;
    }

    // As reach_past_4x3, by the aspect the game plays by (mp_display_list::play_aspect) rather than the window's: what
    // a sprite past 4:3 is kept or dropped by stays in the game's memory (mp_hud_sprite_left).
    int32_t play_reach_past_4x3() {
        float play = mp_display_list::play_aspect();
        bool short_of = !picture_4x3 && (picture_widest > 0.0f) && (picture_widest < play);
        float wide = SCREEN_H * (short_of ? picture_widest : play);
        int32_t reach = (int32_t)std::ceil((wide - SCREEN_W) / 2.0f);
        return std::min(std::max(reach, 0), REACH_MOST);
    }

    // Which panel's group has this sprite as a member, -1 for none, or else which panel's hand's group (hand true).
    int panel_of(uint8_t* rdram, gpr sprite, bool& hand) {
        hand = false;
        for (int i = 0; i < PANELS; i++) {
            const Panel& panel = panels[i];
            if ((panel.group != 0) && has_member(rdram, panel.group, panel.members, sprite)) {
                return i;
            }
        }
        for (int i = 0; i < PANELS; i++) {
            const Panel& panel = panels[i];
            if ((panel.group != 0) && (panel.hand != 0) && has_member(rdram, panel.hand, panel.members, sprite)) {
                hand = true;
                return i;
            }
        }
        return -1;
    }
}

// mp_hud_panel_at(player, group, members, x, place): player's panel is the sprite group at group, its members'
// addresses at members bytes into it, its left edge set at x, and the board moves it by the floats at place.
extern "C" void mp_hud_panel_at(uint8_t* rdram, int32_t player, gpr group, int32_t members, int32_t x, gpr place) {
    if ((player < 0) || (player >= PANELS)) {
        return;
    }
    Panel& panel = panels[player];
    int32_t middle = x + PANEL_HALF;
    if (panel.group != group) {
        forget_items(panel);
        panel.in = 0.0f;
    }
    panel.group = group;
    panel.members = members;
    panel.place = place;
    panel.side = (middle < SCREEN_W / 3) ? -1 : (middle > SCREEN_W * 2 / 3) ? 1 : 0;
    panel.corner = ((middle < 0) || (middle > SCREEN_W)) ? Corner::Stop : Corner::Next;
    panel.last_x = panel.last_y = NAN;
    panel.leapt_x = panel.leapt_y = NAN;
    panel.slide = Line{ NAN, NAN, NAN, NAN };
}

// mp_hud_item_at(player, sprite, place): the board is about to move player's item, the sprite at sprite, which keeps
// its place, x and y, in the floats at place.
extern "C" void mp_hud_item_at(uint8_t* rdram, int32_t player, gpr sprite, gpr place) {
    if ((player < 0) || (player >= PANELS) || (panels[player].group == 0)) {
        return;
    }
    Panel& panel = panels[player];
    Moved* item = moved_item(panel, sprite);
    if (item == nullptr) {
        item = &panel.moved[panel.moved_next];
        *item = Moved{ sprite, place };
        panel.moved_next = (panel.moved_next + 1) % MOVED;
    }
    if (panel.carry_next) {
        panel.carry_next = false;
        item->carried = true;
        item->line.from_x = mem_f32(rdram, place);
        item->line.from_y = mem_f32(rdram, place + 4);
        item->line.to_x = item->line.from_x + panel.carry_x;
        item->line.to_y = item->line.from_y + panel.carry_y;
    }
    if (panel.item == sprite) {
        return;
    }
    panel.item = sprite;
    panel.item_fraction = NAN;
    panel.item_place = place;
    panel.rest_x = mem_f32(rdram, place);
    panel.rest_y = mem_f32(rdram, place + 4);
}

// mp_hud_item_carry(player, x, y): the board is about to carry player's item, the next one it moves, x, y from where it
// is, in a straight line.
extern "C" void mp_hud_item_carry(uint8_t* rdram, int32_t player, float x, float y) {
    if ((player < 0) || (player >= PANELS) || (panels[player].group == 0)) {
        return;
    }
    Panel& panel = panels[player];
    panel.carry_next = true;
    panel.carry_x = x;
    panel.carry_y = y;
}

extern "C" void mp_hud_hand_read(uint8_t* rdram, int32_t player) {
    hand_read = ((player >= 0) && (player < PANELS)) ? player : -1;
}

extern "C" void mp_hud_hand_group(uint8_t* rdram, gpr group) {
    if (hand_read < 0) {
        return;
    }
    // A new hand holds no item yet: the last one's fraction may be where it was put away, over the character.
    panels[hand_read].hand = group;
    panels[hand_read].item_fraction = NAN;
    hand_read = -1;
}

// mp_hud_message_group(group, members): the sprite group at group, its members' addresses at members bytes into it,
// holds a message's letters.
extern "C" void mp_hud_message_group(uint8_t* rdram, gpr group, int32_t members) {
    message_members = members;
    for (gpr known : messages) {
        if (known == group) {
            return;
        }
    }
    messages[messages_next] = group;
    messages_next = (messages_next + 1) % MESSAGES;
}

// The group, or its one member (-1 for all of them), drawn at the side of the window x (where the game has put it) is
// on, left or right of the screen's centre.
namespace {
    void side_set(gpr group, int32_t member, int32_t x) {
        Side* slot = nullptr;
        for (Side& known : sides) {
            if ((known.group == group) && (known.member == member)) {
                slot = &known;
            }
        }
        // A new group takes a slot a killed group left before the oldest slot, so a minigame's HUD made after
        // another's was killed keeps all of its groups.
        for (Side& known : sides) {
            if ((slot == nullptr) && (known.group == 0)) {
                slot = &known;
            }
        }
        if (slot == nullptr) {
            slot = &sides[sides_next];
            sides_next = (sides_next + 1) % SIDES;
        }
        slot->group = group;
        slot->member = member;
        slot->side = (x < HALF) ? -1 : 1;
    }
}

// mp_hud_side_sprites(ids, count, basic, groups, members): count of the game's basic sprites, their indexes s16s at
// ids, in its basic sprites at basic (laid out as BASIC_SIZE says), each a group in the sprite manager's table of
// groups' addresses at groups, its members' addresses at members bytes into it. Each is drawn at the side of the
// window its x (where the game has put it) is on, left or right of the screen's centre.
extern "C" void mp_hud_side_sprites(uint8_t* rdram, gpr ids, int32_t count, gpr basic, gpr groups, int32_t members) {
    side_members = members;
    for (int32_t i = 0; i < count; i++) {
        int16_t id = (int16_t)MEM_H(i * 2, ids);
        if (id < 0) {
            continue;
        }
        gpr sprite = basic + id * BASIC_SIZE;
        int16_t index = (int16_t)MEM_H(BASIC_GROUP, sprite);
        int16_t x = (int16_t)MEM_H(BASIC_X, sprite);
        if (index < 0) {
            continue;
        }
        gpr group = (gpr)(int32_t)MEM_W(index * 4, groups);
        if (group != 0) {
            side_set(group, -1, x);
        }
    }
}

// mp_hud_side_group(group, members, x): the group at group, its members' addresses at members bytes into it, is a
// minigame's corner HUD the game made as a sprite group of its own rather than of basic sprites (Mario Party 3's
// Rockin' Raceway, a player's portrait and carrots), put at x on the screen: it is drawn at the side of the window x
// is on, as mp_hud_side_sprites draws one.
extern "C" void mp_hud_side_group(uint8_t* rdram, gpr group, int32_t members, int32_t x) {
    side_members = members;
    if (group != 0) {
        side_set(group, -1, x);
    }
}

// mp_hud_side_member(group, members, member, x): as mp_hud_side_group, for one member of the group (its index, the
// members' order), put at x on the screen, where one group holds all four corners: Mario Party 2's Quicksand Cache, each
// player's name, coin, "x" and digits, the left corners' and the right's in one group. Called again for the member, it
// takes the new x.
extern "C" void mp_hud_side_member(uint8_t* rdram, gpr group, int32_t members, int32_t member, int32_t x) {
    side_members = members;
    if (group != 0) {
        side_set(group, member, x);
    }
}

extern "C" void mp_hud_split_member(uint8_t* rdram, gpr group, int32_t members, int32_t member, int32_t middle);

// mp_hud_split_group(group, members, middle): the group at group, its members' addresses at members bytes into it, is
// drawn over a piece of a split screen (a camera's view drawn as CAMERA_VIEW_SPLIT, patches/camera_view.c) whose middle
// is at x middle on the screen: in a wider window it is moved as far as that piece's middle is (split_times), so it
// stays over the piece's scene (Mario Party's Face Lift, each player's hand over their face, a quarter of the screen).
// Until the group is killed; called again for a group, it takes the new middle.
extern "C" void mp_hud_split_group(uint8_t* rdram, gpr group, int32_t members, int32_t middle) {
    mp_hud_split_member(rdram, group, members, -1, middle);
}

// mp_hud_split_member(group, members, member, middle): as mp_hud_split_group, for one member of the group (its index,
// the members' order), where a group has one member over each piece: Mario Party 2's Dungeon Dash, a stick's prompt over
// each team's half, both teams' in one group. Called again for the member, it takes the new middle.
extern "C" void mp_hud_split_member(uint8_t* rdram, gpr group, int32_t members, int32_t member, int32_t middle) {
    split_members = members;
    if (group == 0) {
        return;
    }
    Split* slot = nullptr;
    for (Split& known : splits) {
        if ((known.group == group) && (known.member == member)) {
            slot = &known;
        }
    }
    for (Split& known : splits) {
        if ((slot == nullptr) && (known.group == 0)) {
            slot = &known;
        }
    }
    if (slot == nullptr) {
        slot = &splits[splits_next];
        splits_next = (splits_next + 1) % SIDES;
    }
    slot->group = group;
    slot->member = member;
    slot->middle = (float)middle;
}

extern "C" void mp_hud_slide_group_at(uint8_t* rdram, gpr group, int32_t members, int32_t rest, gpr place);

// mp_hud_slide_group(group, members, rest): the group at group, its members' addresses at members bytes into it, slides
// in from past the screen's left or right edge to rest with its middle at x rest: see the header. Until the group is
// killed; called again for a group, it takes the new rest.
extern "C" void mp_hud_slide_group(uint8_t* rdram, gpr group, int32_t members, int32_t rest) {
    mp_hud_slide_group_at(rdram, group, members, rest, 0);
}

// mp_hud_slide_group_at(group, members, rest, place): the same for a group whose sprites the game moves all at once, by
// the float at place, which rests at rest: each is drawn as far out as the others.
extern "C" void mp_hud_slide_group_at(uint8_t* rdram, gpr group, int32_t members, int32_t rest, gpr place) {
    slide_members = members;
    if (group == 0) {
        return;
    }
    Slide* slot = nullptr;
    for (Slide& known : slides) {
        if (known.group == group) {
            slot = &known;
        }
    }
    for (Slide& known : slides) {
        if ((slot == nullptr) && (known.group == 0)) {
            slot = &known;
        }
    }
    if (slot == nullptr) {
        slot = &slides[slides_next];
        slides_next = (slides_next + 1) % SLIDES;
    }
    slot->group = group;
    slot->rest = (float)rest;
    slot->place = place;
}

// mp_hud_bar(ids, count, basic, groups, members, top, bottom): count of the game's basic sprites, their indexes at ids
// (as mp_hud_side_sprites reads them), are the pieces of a bar across the screen, whose sprites are over it from row top
// of the screen up to bottom. Every sprite drawn from one of the pieces' pictures (the bar's other tiles, the same
// picture over and over) is stretched with the screen over the window, as a picture, and every other sprite drawn with
// its y over the bar where its x falls on the stretched bar, at its own size: a minigame's progress bar between its
// two views (Mario Party's Bobsled Run), its racers' icons going from its start to its finish. Until the pieces'
// groups are killed.
namespace {
    // The group of basic sprite id, or 0 where it has none with a sprite in it.
    gpr basic_group(uint8_t* rdram, int16_t id, gpr basic, gpr groups) {
        if (id < 0) {
            return 0;
        }
        int16_t index = (int16_t)MEM_H(BASIC_GROUP, basic + id * BASIC_SIZE);
        if (index < 0) {
            return 0;
        }
        gpr group = (gpr)(int32_t)MEM_W(index * 4, groups);
        return ((group == 0) || (MEM_HU(GROUP_COUNT, group) == 0)) ? 0 : group;
    }

    // Forgets the bar and what goes with it, for one of the game's sprites, their members' offset in a group and the
    // rows over it as given.
    void bar_start(int32_t members, int32_t top, int32_t bottom, bool floats) {
        std::memset(bar, 0, sizeof(bar));
        std::memset(bar_follows, 0, sizeof(bar_follows));
        bar_members = members;
        bar_top = top;
        bar_bottom = bottom;
        bar_float = floats;
    }

    // The bar's piece i, from basic sprite id: its group and its picture's data, a pointer at data in its sprite.
    void bar_piece(uint8_t* rdram, int32_t i, int16_t id, gpr basic, gpr groups, int32_t members, int32_t data) {
        gpr group = basic_group(rdram, id, basic, groups);
        if (group == 0) {
            return;
        }
        gpr sprite = (gpr)(int32_t)MEM_W(members, group);
        bar[i].group = group;
        bar[i].data = (gpr)(int32_t)MEM_W(data, sprite);
    }
}

extern "C" void mp_hud_bar(uint8_t* rdram, gpr ids, int32_t count, gpr basic, gpr groups, int32_t members,
                           int32_t top, int32_t bottom) {
    bar_start(members, top, bottom, false);
    for (int32_t i = 0; (i < count) && (i < BAR_PIECES); i++) {
        bar_piece(rdram, i, (int16_t)MEM_H(i * 2, ids), basic, groups, members, SPRITE_DATA);
    }
}

// mp_hud_bar_float(id, basic, groups, members, top, bottom): mp_hud_bar for a game whose sprites are Mario Party 2's
// (x and y floats, the sprite's centre), with one piece, basic sprite id: Sky Pilots' strip of clouds between its two
// views, ten tiles of one picture, its teams' icons and its finish post over it.
extern "C" void mp_hud_bar_float(uint8_t* rdram, int32_t id, gpr basic, gpr groups, int32_t members, int32_t top,
                                 int32_t bottom) {
    bar_start(members, top, bottom, true);
    bar_piece(rdram, 0, (int16_t)id, basic, groups, members, FLOAT_SPRITE_DATA);
}

// mp_hud_bar_floats(ids, count, basic, groups, members, top, bottom): mp_hud_bar_float with count pieces, their basic
// sprites' indexes s16s at ids, as mp_hud_bar reads them: Mario Party 2's Bobsled Run's progress bar between its two
// views, nineteen tiles of one picture and its finish line, a picture of its own, its racers' icons and its flag over it.
extern "C" void mp_hud_bar_floats(uint8_t* rdram, gpr ids, int32_t count, gpr basic, gpr groups, int32_t members,
                                  int32_t top, int32_t bottom) {
    bar_start(members, top, bottom, true);
    for (int32_t i = 0; (i < count) && (i < BAR_PIECES); i++) {
        bar_piece(rdram, i, (int16_t)MEM_H(i * 2, ids), basic, groups, members, FLOAT_SPRITE_DATA);
    }
}

// recomp_hud_bar_follow(group, lead), a native the patches call: the sprites of the group at group, over the bar, go
// with the first sprite of the group at lead (0 for none any more), and are drawn as far from it as the game puts them:
// see the header. It holds until either group is killed or another bar is made.
namespace {
    void bar_follow(gpr group, gpr lead) {
        if (group == 0) {
            return;
        }
        BarFollow* free = nullptr;
        for (BarFollow& known : bar_follows) {
            if (known.group == group) {
                known = (lead != 0) ? BarFollow{ group, lead } : BarFollow{};
                return;
            }
            if ((known.group == 0) && (free == nullptr)) {
                free = &known;
            }
        }
        if ((lead != 0) && (free != nullptr)) {
            *free = BarFollow{ group, lead };
        }
    }
}

extern "C" void recomp_hud_bar_follow(uint8_t* rdram, recomp_context* ctx) {
    bar_follow((gpr)(int32_t)ctx->r4, (gpr)(int32_t)ctx->r5);
}

// mp_hud_bar_follow(id, lead, basic, groups): recomp_hud_bar_follow with basic sprites' indexes, as mp_hud_bar_float
// has them. Called again for the same sprites it changes nothing, so a hook may call it each frame.
extern "C" void mp_hud_bar_follow(uint8_t* rdram, int32_t id, int32_t lead, gpr basic, gpr groups) {
    bar_follow(basic_group(rdram, (int16_t)id, basic, groups), basic_group(rdram, (int16_t)lead, basic, groups));
}

extern "C" void mp_hud_group_killed(uint8_t* rdram, gpr group) {
    for (gpr& known : messages) {
        if (known == group) {
            known = 0;
        }
    }
    for (Side& known : sides) {
        if (known.group == group) {
            known.group = 0;
        }
    }
    for (Split& known : splits) {
        if (known.group == group) {
            known.group = 0;
        }
    }
    for (Slide& known : slides) {
        if (known.group == group) {
            known.group = 0;
        }
    }
    for (BarPiece& piece : bar) {
        if (piece.group == group) {
            piece.group = 0;
        }
    }
    for (BarFollow& known : bar_follows) {
        if ((known.group == group) || (known.lead == group)) {
            known = BarFollow{};
        }
    }
    for (Window& window : windows) {
        if (window.group == group) {
            window = Window();
        }
    }
    for (Panel& panel : panels) {
        if (panel.group == group) {
            panel.group = 0;
            forget_items(panel);
        }
        if (panel.hand == group) {
            panel.hand = 0;
        }
    }
}

extern "C" void mp_hud_reset(uint8_t* rdram) {
    std::memset(messages, 0, sizeof(messages));
    std::memset(sides, 0, sizeof(sides));
    std::memset(splits, 0, sizeof(splits));
    std::memset(slides, 0, sizeof(slides));
    std::memset(bar, 0, sizeof(bar));
    std::memset(bar_follows, 0, sizeof(bar_follows));
    for (Window& window : windows) {
        window = Window();
    }
    picture_tint = 0;
    tints_seen.clear();
    for (Panel& panel : panels) {
        panel.group = 0;
        panel.hand = 0;
        forget_items(panel);
    }
    hand_read = -1;
    nudges.clear();
    lowered.clear();
    glides.clear();
    zooms.clear();
    own_sprites.clear();
    own_led = false;
    cursor_rows.clear();
    leap_unpairing = false;
    leap_seen.clear();
    sprite_leapt = false;
    leap_flipped = false;
    leap_was = false;
    leap_turned = false;
    leap_drawn = true;
    sprite_stepped = false;
    sprite_step_moved = false;
    tints_frame = 0;
    turned_sprites.clear();
    sprite_drawn_past.clear();
    sprite_reach_kept.clear();
}

// recomp_hud_widest(widest), a native the patches call, its float in f12.
extern "C" void recomp_hud_widest(uint8_t* rdram, recomp_context* ctx) {
    picture_widest = ctx->f12.fl;
    picture_4x3 = (picture_widest > 0.0f) && (picture_widest <= 4.0f / 3.0f);
}

// recomp_hud_front_pictures(on), a native the patches call, on in a0.
extern "C" void recomp_hud_front_pictures(uint8_t* rdram, recomp_context* ctx) {
    front_pictures = ctx->r4 != 0;
}

// recomp_hud_picture_sides(sides), a native the patches call, sides in a0.
extern "C" void recomp_hud_picture_sides(uint8_t* rdram, recomp_context* ctx) {
    int32_t sides = (int32_t)ctx->r4;
    picture_sides = ((sides == SIDES_CARRIED) || (sides == SIDES_FILLED)) ? sides : SIDES_BLACK;
}

// A 4:3 picture whose sides are filled (recomp_hud_picture_sides) isn't one to src/wipe.cpp, whose wipe covers the
// window then.
bool mp_display_list::picture_is_4x3() {
    return picture_4x3 && (picture_sides == SIDES_BLACK);
}

float mp_display_list::picture_short_half() {
    if (picture_4x3 || (picture_widest <= 0.0f) || (picture_widest >= picture_aspect())) {
        return 0.0f;
    }
    return SCREEN_H * picture_widest / 2.0f;
}

extern "C" void mp_hud_sprite_width(uint8_t* rdram, float width) {
    sprite_width = width;
}

extern "C" void mp_hud_sprite_scale(uint8_t* rdram, float scale) {
    sprite_scale = scale;
}

extern "C" void mp_hud_sprite_at(uint8_t* rdram, float x, float y) {
    sprite_x = x;
    sprite_y = y;
    sprite_at = true;
}

extern "C" void mp_hud_sprite_box(uint8_t* rdram, float left, float right) {
    box_left = left;
    box_right = right;
    sprite_box = true;
}

extern "C" void mp_hud_sprite_height(uint8_t* rdram, float height) {
    sprite_height = height;
}

extern "C" void mp_hud_sprite_texels(uint8_t* rdram, gpr texels, int32_t bytes) {
    sprite_texels = texels;
    sprite_texel_bytes = bytes;
}

extern "C" void mp_hud_sprite_groups(uint8_t* rdram, gpr groups, int32_t count, int32_t members) {
    group_table = groups;
    group_slots = (groups != 0) ? count : 0;
    group_members = members;
}

namespace {
    // Where the sprite being drawn starts in the display list, from mp_hud_sprite_start, for join_strips: 0 for none.
    gpr sprite_start = 0;
    // Where the sprite's own commands start: sprite_start, past the commands it opened with there (open_emit). What
    // reads or turns the sprite's commands as it ends goes from here: RT64's extended commands have plain numbers where
    // a command's code is, and a gathered panel's alignment at the right in a 32:9 window, 0xF5xx, was taken for a
    // gDPSetTile and turned as one (unpair_rescaled), its strips drawn 512 pixels too wide, to the window's side.
    gpr sprite_body = 0;
    // The sprite being drawn, from mp_hud_sprite_start, for unpair_rescaled.
    gpr sprite_drawn = 0;
    // The key of the picture mp_hud_strips_picture_start started, for unpair_rescaled at mp_hud_view_picture_end: 0 for
    // none.
    gpr strips_key = 0;

    // A sprite drawn in strips, as unpair_rescaled last saw it: its first strip's steps, where its strips were (for a
    // picture), how they lay (strip_layout; starts and ends, by each strip's first texel alone and by its last), whether
    // its tiles are turned (unpair_tile), whether it was an overlapped picture growing or shrinking (each strip a line
    // under the next, with no joins), and whether a strip was at the screen's left or top edge.
    // A strip as scrolled() compares it: the picture it is drawn from (its SetTImg's address), its tile, the texel at
    // its corner (or at its far edge on a side strip_layout says the game cut it at), whether a join goes under it,
    // where that corner is and its edges (quarter pixels).
    struct Laid {
        uint32_t image;
        int32_t tile, s, t, joined;
        int32_t x, y, xl, yl, xh, yh;
    };

    struct Scaled {
        int32_t dsdx, dtdy;
        bool turned;
        uint64_t placed, layout;
        bool grown = false;
        std::vector<Laid> lying;
        uint64_t starts = 0, ends = 0;
        bool at_edge = false;
    };

    // By the sprite's address.
    std::unordered_map<gpr, Scaled> scaled;

    // A sprite drawn in strips, as join_strips last saw it: its first strip's steps, and how many times in a row since
    // they last changed it has been drawn at them.
    struct Steps {
        int32_t dsdx, dtdy;
        int still;
    };

    // By the sprite's address.
    std::unordered_map<gpr, Steps> sprite_steps;

    // A display list's command, its two words.
    struct Command {
        uint32_t w0, w1;
    };

    // The most commands a sprite is drawn with that join_strips looks at: a frame of 320 by 240 a few rows at a time
    // is a few hundred, and Mario Party 3's Ridiculous Relay draws a scenery sprite in 160 to 175 strips of 12, around
    // 2048. It was 2048: as a column scrolled in the sprite went past it, was left as the game drew it, its tiles not
    // turned (unpair_rescaled) as they had been since they last were, and RT64 paired none of its strips with the frame
    // before's; as one scrolled off it came back under it, and again none, so the scenery stood still in the frame
    // between each time (n64hub/mario-party-trinity-recomp#334).
    constexpr int SPRITE_COMMANDS = 8192;
    // One texel in s10.5, a texture rectangle's coordinates' format.
    constexpr int32_t TEXEL = 32;
    // One texel a pixel in s5.10, a texture rectangle's steps' format.
    constexpr int32_t STEP_ONE = 1 << 10;
    // The farthest a strip moves from one frame to the next that scrolled() takes for a scroll, in quarter pixels:
    // 32 pixels, past any scene's scrolling speed, short of a frame's width that one wrapping around jumps.
    constexpr int32_t SCROLL_REACH = 32 * 4;

    // A texture rectangle of a sprite's (three commands, gSPTextureRectangle): where it is (in quarter pixels), its
    // texture coordinates (s10.5) and steps (s5.10), and what it is drawn from: the texture image, the load tile's
    // settings, its own tile's, the last load (a LoadTile, or 0 words after any other) and its tile's size.
    struct Strip {
        int index;
        int tile;
        int32_t xl, yl, xh, yh;
        int32_t s, t, dsdx, dtdy;
        Command image, load_tile, own_tile, load, size;
        // A strip of a picture drawn behind the scene (join_strips' lined) under another: its top on a line's top, moved
        // down onto it with its texture coordinates where it was part way down one, so they may start part way into
        // its first row, and its load may begin with the last row of the one above's. A picture a game draws in its
        // own code (join_strips' edged) has its strips lined so too.
        bool lined = false;
    };

    bool same(const Command& a, const Command& b) {
        return (a.w0 == b.w0) && (a.w1 == b.w1);
    }

    // A LoadTile's or SetTileSize's first and last row (its top and bottom, 10.2) in whole texels: -1 for a part one.
    int32_t first_row(const Command& c) {
        return ((c.w0 & 0xFFF) % 4 == 0) ? (int32_t)(c.w0 & 0xFFF) / 4 : -1;
    }

    int32_t last_row(const Command& c) {
        return ((c.w1 & 0xFFF) % 4 == 0) ? (int32_t)(c.w1 & 0xFFF) / 4 : -1;
    }

    // Its left and right together.
    uint32_t columns(const Command& c) {
        return ((c.w0 >> 12) & 0xFFF) | (((c.w1 >> 12) & 0xFFF) << 12);
    }

    // c with its first and last row these.
    Command with_rows(const Command& c, int32_t first, int32_t last) {
        return {(c.w0 & ~0xFFFu) | (uint32_t)(first * 4), (c.w1 & ~0xFFFu) | (uint32_t)(last * 4)};
    }

    // Whether strip's tile is as wide as the columns its load filled, counted in bits: a texture of 4 bits a texel is
    // loaded as one of 8 (gDPLoadTextureTile_4b), two of the tile's texels to each loaded one, the last of which may
    // hold one past the tile's right edge. A load's right edge part way into a texel loads that texel (Mario Party 3's
    // speech bubble, 180 texels of 4 bits, loads 89.5 of 8 bits).
    bool loaded_columns(const Strip& strip) {
        int32_t load_bits = 4 << ((strip.load_tile.w0 >> 19) & 3);
        int32_t own_bits = 4 << ((strip.own_tile.w0 >> 19) & 3);
        int32_t load_left = (strip.load.w0 >> 12) & 0xFFF;
        int32_t load_right = (strip.load.w1 >> 12) & 0xFFF;
        int32_t left = (strip.size.w0 >> 12) & 0xFFF;
        int32_t right = (strip.size.w1 >> 12) & 0xFFF;
        if ((load_left % 4 != 0) || (left % 4 != 0) || (right % 4 != 0)) {
            return false;
        }
        int32_t loaded_to = (load_right / 4 + 1) * load_bits;
        int32_t to = (right / 4 + 1) * own_bits;
        return (left / 4 * own_bits == load_left / 4 * load_bits) && (to <= loaded_to) && (loaded_to - to < load_bits);
    }

    // Whether strip is drawn from rows of its texture a LoadTile put in TMEM, its tile those rows and its texture
    // coordinates the texture's, at least four rows, so a join can load four rows in their place. A cut one (the
    // first of a sprite's strips, which the game may have cut at the screen's top edge) may load fewer, the strip
    // under it holding four in the same tile, and its texture coordinates may start anywhere in its rows.
    bool whole_rows(const Strip& strip, bool cut = false) {
        int32_t first = first_row(strip.load);
        int32_t last = last_row(strip.load);
        return ((strip.load.w0 >> 24) == 0xF4) && (strip.image.w0 != 0) && (strip.load_tile.w0 != 0) &&
               (strip.own_tile.w0 != 0) && (first >= 0) && (last >= first + (cut ? 0 : 3)) &&
               (first_row(strip.size) == first) && (last_row(strip.size) == last) && loaded_columns(strip) &&
               (cut ? ((strip.t >= first * TEXEL) && (strip.t < (last + 1) * TEXEL))
                    : (strip.lined ? ((strip.t >= first * TEXEL) && (strip.t < (first + 1) * TEXEL))
                                   : (strip.t == first * TEXEL)));
    }

    // The bits of one texel of a tile setting's (a SetTile's) and the bytes one of its rows takes in TMEM (its line, in
    // 64-bit words).
    int32_t texel_bits(const Command& tile) {
        return 4 << ((tile.w0 >> 19) & 3);
    }

    int32_t row_bytes(const Command& tile) {
        return (int32_t)((tile.w0 >> 9) & 0x1FF) * 8;
    }

    // Whether strip is drawn from whole rows of its texture a LoadBlock put in TMEM from the start of its texture image
    // (the image set at each strip's first row: Mario Party 3's speech bubble, 192 texels of 4-bit colour indices in
    // strips of 21 rows), its tile those rows and its texture coordinates the texture's, at least four rows.
    bool block_rows(const Strip& strip) {
        int32_t first = first_row(strip.size);
        int32_t last = last_row(strip.size);
        int32_t bytes = row_bytes(strip.own_tile);
        int32_t right = (strip.size.w1 >> 12) & 0xFFF;
        int32_t loaded = ((strip.load.w1 >> 12) & 0xFFF) + 1;
        return ((strip.load.w0 >> 24) == 0xF3) && ((strip.load.w0 & 0xFFFFFF) == 0) && (strip.image.w0 != 0) &&
               (strip.load_tile.w0 != 0) && (strip.own_tile.w0 != 0) &&
               ((strip.load_tile.w0 & 0x1FF) == (strip.own_tile.w0 & 0x1FF)) && (first >= 0) && (last >= first + 3) &&
               (bytes > 0) && (((strip.size.w0 >> 12) & 0xFFF) == 0) && (right % 4 == 0) &&
               ((right / 4 + 1) * texel_bits(strip.own_tile) <= bytes * 8) &&
               (loaded * texel_bits(strip.load_tile) == (last - first + 1) * bytes * 8) && (strip.t == first * TEXEL);
    }

    // The load of the four rows each side of the join of strip a with the next, from row - 2 to row + 1 (row the next
    // strip's first): a's LoadTile for those rows, or, for a LoadBlock, one that starts that far into a's texture image,
    // which is still set when the join is drawn, so the join sets no image of its own. A LoadTile's goes on to last.
    Command join_load(const Strip& a, int32_t row, int32_t last) {
        if ((a.load.w0 >> 24) == 0xF4) {
            return with_rows(a.load, row - 2, last);
        }
        int32_t per_row = row_bytes(a.own_tile) * 8 / texel_bits(a.load_tile);
        uint32_t first = (uint32_t)((row - 2 - first_row(a.size)) * per_row);
        uint32_t end = first + 4 * (uint32_t)per_row - 1;
        return {(a.load.w0 & 0xFF000000u) | (first << 12), (a.load.w1 & 0xFF000FFFu) | (end << 12)};
    }

    // Whether b's rows go on from a's in the texture both are loaded from, with a LoadTile from one texture image or a
    // LoadBlock from an image set at each one's first row, a's image as many rows on as a has, and whether a join of
    // the two can load the four rows each side of it. A cut a (whole_rows) goes on to b if b is at least two rows
    // into the texture, so the join's four rows start in it.
    bool next_rows(const Strip& a, const Strip& b, bool cut) {
        if (whole_rows(a, cut) && whole_rows(b)) {
            return same(a.image, b.image) && (columns(a.load) == columns(b.load)) &&
                   ((last_row(a.load) + 1 == first_row(b.load)) ||
                    (b.lined && (last_row(a.load) == first_row(b.load)) && (first_row(b.load) > first_row(a.load)))) &&
                   (first_row(b.load) >= 2);
        }
        if (!block_rows(a) || !block_rows(b)) {
            return false;
        }
        int32_t rows = last_row(a.size) - first_row(a.size) + 1;
        int32_t per_row = row_bytes(a.own_tile) * 8 / texel_bits(a.load_tile);
        return (a.image.w0 == b.image.w0) && (b.image.w1 == a.image.w1 + (uint32_t)(rows * row_bytes(a.own_tile))) &&
               ((a.load.w1 & 0xFFF) == (b.load.w1 & 0xFFF)) && (last_row(a.size) + 1 == first_row(b.size)) &&
               ((rows + 2) * per_row <= 0x1000);
    }

    // How far a strip's texture coordinate goes in height quarter pixels at its step dtdy, in s10.5, the nearest: one
    // texel (TEXEL) where height is one texel's exactly (a sprite drawn 1, 2 or 4 times as tall).
    int32_t texels_down(int32_t height, int32_t dtdy) {
        return (height * dtdy + 64) / 128;
    }

    // How far a's texture coordinate at its bottom edge is past b's first row (b's at its top edge), in s10.5 by 128:
    // within a's height in quarter pixels where a's step, rounded to an s5.10, takes it there, and up to a texel either
    // way where the game rounded each strip's height to whole lines (Mario Party 3's speech bubble, strips of 21 rows,
    // drawn 16 lines tall at 1307/1024 texels a line, ends 0.58 of a texel short of the next).
    int32_t join_miss(const Strip& a, const Strip& b) {
        return a.t * 128 + (a.yh - a.yl) * a.dtdy - b.t * 128;
    }

    // Where the join of a and b, height quarter pixels each side of their edge, starts in the texture (s10.5): as b's
    // coordinates go, a texel's height up from b's first row, where a's go on to it; else where a's go, so it bridges
    // a's miss down to b's coordinates at its bottom edge (join_step).
    int32_t join_top(const Strip& a, const Strip& b, int32_t height) {
        if (std::abs(join_miss(a, b)) <= (a.yh - a.yl)) {
            return b.t - texels_down(height, a.dtdy);
        }
        return a.t + ((b.yl - height - a.yl) * a.dtdy + 64) / 128;
    }

    // The join's step (s5.10): from its top (join_top) to b's coordinates at its bottom edge over its two heights; a's
    // own where a's coordinates go on to b's.
    int32_t join_step(const Strip& a, const Strip& b, int32_t height) {
        if (std::abs(join_miss(a, b)) <= (a.yh - a.yl)) {
            return a.dtdy;
        }
        int32_t bottom = b.t + texels_down(height, a.dtdy);
        return ((bottom - join_top(a, b, height)) * 128 + height) / (2 * height);
    }

    // Where strip b goes on from strip a (the next rows of the same texture, drawn right under it as wide and at the
    // same scale, from twice its size down to half), how tall one texel is drawn in quarter pixels, as the nearest
    // whole number of lines, at least one (so the join and the strips beside it are edged on lines' tops where the join
    // is; see the header): 0 where it doesn't. A texel's height needn't be whole lines (Mario Party's Cast Aways draws
    // its sky 13/6 times as tall, 2.17 of them, so 2). b goes on from a where a's coordinates at its bottom edge are
    // within a texel of b's first row (join_miss), and the join starts in the texture no more than two rows above it,
    // so the four rows it loads cover it. At a scale not whole lines a texel, only a join on a line's top is drawn: one
    // part way down a line (a sprite growing through it) would start each rectangle's rows from the line above.
    // A strip with no join above it (the first) joins the next while it is at least a texel tall, the join drawing
    // the rest of it, and may be one the game cut at the screen's top edge (whole_rows): left out, the strip under it
    // started a texel higher in the game frames it was the first, and RT64 paired it with nothing as it changed size
    // and stepped while the strips below it moved (see the header).
    int32_t join_height(const Strip& a, const Strip& b, int32_t above) {
        if ((a.tile != b.tile) || (a.xl != b.xl) || (a.xh != b.xh) || (a.yh != b.yl) || (a.s != b.s) ||
            (a.dsdx != b.dsdx) || (a.dtdy != b.dtdy) || (a.dtdy <= 0) || (a.dtdy > 2 * STEP_ONE)) {
            return 0;
        }
        int32_t height = 4 * ((STEP_ONE + a.dtdy / 2) / a.dtdy);
        if ((((4 * STEP_ONE) % a.dtdy != 0) || (a.dtdy > STEP_ONE)) && (b.yl % 4 != 0)) {
            return 0;
        }
        bool first = (above == 0);
        if ((first ? ((a.yh - a.yl) < height) : ((a.yh - a.yl) <= 2 * height)) || ((b.yh - b.yl) <= 2 * height) ||
            (std::abs(join_miss(a, b)) > TEXEL * 128) || !same(a.load_tile, b.load_tile) ||
            !same(a.own_tile, b.own_tile) || !next_rows(a, b, first)) {
            return 0;
        }
        int32_t top = join_top(a, b, height);
        if ((top < b.t - 2 * TEXEL) || (top >= b.t)) {
            return 0;
        }
        return height;
    }

    // gbi.h's G_IM_FMT_CI and G_IM_SIZ_4b: 4-bit colour indices, the one texture whose tile's palette is read (an 8-bit
    // one takes the whole TLUT).
    constexpr uint32_t FMT_CI = 2;
    constexpr uint32_t SIZ_4B = 0;

    // A tile's masks (bits 4 to 7 of a SetTile's second word) and maskt (bits 14 to 17).
    constexpr uint32_t MASK_S = 0xFu << 4;
    constexpr uint32_t MASK_T = 0xFu << 14;

    // A tile setting's pair key (RT64's LoadTile::pairKey): the top five bits of a SetTile's second word, which the
    // console reads nothing from. RT64 (N64Recomp-browser v0.350.0 on) pairs a texture rectangle with none of another
    // key, so turning a bit of it unpairs the rectangle from those of the frame before and changes nothing it draws.
    // Each kind of unpairing turns a bit of its own, so two of one sprite in a game frame never cancel: a sprite's,
    // scene's or tint's (unpair_tile), a leap's or a window's step's (flip_drawn_tiles), a split screen's lower
    // piece's, and a panel's (by panel_key, all five bits: no panel is part of a split screen's scene, and one of its
    // sprites that is unpaired as well takes the number of another of its members, still not its own).
    // They said it in fields the console reads nothing from as the tile stood: a mirror bit without a mask and the
    // palette until v0.333.0, then a mask of 10 (1024 texels) with the clamp bit. RT64 left each out of what it compares
    // in turn, as tiles that sample the same (v0.333.0, v0.341.0), and paired again everything they unpaired.
    constexpr uint32_t KEY_TURNED = 1u << 27;
    constexpr uint32_t KEY_LEAPT = 1u << 28;
    constexpr uint32_t KEY_LOWER = 1u << 29;

    // The pair key of a sprite paired only with itself (own_sprite), from its pairing (1 to PAIRINGS - 1), which the
    // bits above are turned in like any other. The key's 5 bits hold 31 besides 0, so two pairings 31 apart have the
    // same.
    constexpr uint32_t own_key(uint32_t pairing) {
        return (pairing == 0) ? 0 : ((1 + ((pairing - 1) % 31)) << 27);
    }

    // Turns a tile setting's second word (w1) the other way of two that draw the same and that RT64 pairs with nothing
    // of each other's: turned twice, it pairs with those as the game set it again.
    void unpair_tile(uint32_t& w1) {
        w1 ^= KEY_TURNED;
    }

    // Where a texture image (gDPSetTextureImage's address: a KSEG0 or physical one, or in a segment the same commands
    // set, segments, each 0 where they didn't) lies in RDRAM, as an address MEM_BU reads; 0 for one in a segment not
    // known or past 8 MB.
    gpr image_address(uint32_t address, const uint32_t* segments) {
        uint32_t segment = (address >> 24) & 0x0F;
        if (segment != 0) {
            if ((segments == nullptr) || (segments[segment] == 0)) {
                return 0;
            }
            address = segments[segment] + (address & 0x00FFFFFFu);
        }
        uint32_t physical = address & 0x00FFFFFFu;
        return (physical < 0x800000u) ? (gpr)(int32_t)(0x80000000u | physical) : 0;
    }

    // Whether every texel a strip loaded (its load, a LoadTile or LoadBlock from its texture image) is opaque as its
    // own tile reads it: RGBA16 with its alpha bit set, RGBA32 with alpha 255, or colour indices (CI4 in the tile's
    // palette, CI8) whose entries in the palette last loaded (palette, the texture image a LoadTLUT loaded from;
    // tlut, its tile's settings; tlut_load, the LoadTLUT) are RGBA16 with the alpha bit set. False for any other
    // format, a load of none of those, or one larger than a picture's strip loads (a few rows of 320).
    bool strip_texels_opaque(uint8_t* rdram, const Strip& strip, const Command& palette, const Command& tlut,
                             const Command& tlut_load, const uint32_t* segments) {
        constexpr uint32_t MOST_BYTES = 0x4000;
        uint32_t op = strip.load.w0 >> 24;
        gpr address = image_address(strip.image.w1, segments);
        if (((op != 0xF4) && (op != 0xF3)) || (address == 0)) {
            return false;
        }
        uint32_t width = (strip.image.w0 & 0xFFF) + 1;
        uint32_t image_size = (strip.image.w0 >> 19) & 3;
        uint32_t uls = ((strip.load.w0 >> 12) & 0xFFF) >> 2;
        uint32_t ult = (strip.load.w0 & 0xFFF) >> 2;
        // Each run of bytes it loaded: [first, end) from the image's start; a row each for a LoadTile.
        std::vector<std::pair<uint32_t, uint32_t>> runs;
        auto bytes = [&](uint32_t texels) { return (image_size == 0) ? texels / 2 : texels << (image_size - 1); };
        if (op == 0xF4) {
            uint32_t lrs = ((strip.load.w1 >> 12) & 0xFFF) >> 2;
            uint32_t lrt = (strip.load.w1 & 0xFFF) >> 2;
            if ((lrs < uls) || (lrt < ult) || (bytes((lrs - uls + 1) * (lrt - ult + 1)) > MOST_BYTES)) {
                return false;
            }
            for (uint32_t row = ult; row <= lrt; row++) {
                runs.push_back({bytes(row * width + uls), bytes(row * width + lrs + 1)});
            }
        } else {
            uint32_t texels = ((strip.load.w1 >> 12) & 0xFFF) + 1;
            if (bytes(texels) > MOST_BYTES) {
                return false;
            }
            runs.push_back({bytes(ult * width + uls), bytes(ult * width + uls + texels)});
        }
        uint32_t format = (strip.own_tile.w0 >> 21) & 7;
        uint32_t size = (strip.own_tile.w0 >> 19) & 3;
        // A palette entry's alpha bit, by its index among the tile's 256 (TMEM's upper half, a word each).
        gpr palette_address = image_address(palette.w1, segments);
        int32_t first_entry = (int32_t)(tlut.w0 & 0x1FF) - 256 + (int32_t)(((tlut_load.w0 >> 12) & 0xFFF) >> 2);
        int32_t entries = (int32_t)(((tlut_load.w1 >> 12) & 0xFFF) >> 2) + 1;
        uint32_t base = ((strip.own_tile.w1 >> 20) & 0xF) * 16;
        auto entry_opaque = [&](uint32_t index) {
            int32_t at = (int32_t)(base + index) - first_entry;
            return (palette_address != 0) && ((tlut_load.w0 >> 24) == 0xF0) && (at >= 0) && (at < entries) &&
                   ((MEM_BU(at * 2 + 1, palette_address) & 1) != 0);
        };
        for (const auto& [first, end] : runs) {
            for (uint32_t at = first; at < end; at++) {
                uint8_t byte = MEM_BU(at, address);
                bool opaque;
                if ((format == 0) && (size == 2)) {
                    opaque = ((at & 1) == 0) || ((byte & 1) != 0);
                } else if ((format == 0) && (size == 3)) {
                    opaque = ((at & 3) != 3) || (byte == 0xFF);
                } else if ((format == 2) && (size == 0)) {
                    opaque = entry_opaque(byte >> 4) && entry_opaque(byte & 0xF);
                } else if ((format == 2) && (size == 1)) {
                    base = 0;
                    opaque = entry_opaque(byte);
                } else {
                    opaque = false;
                }
                if (!opaque) {
                    return false;
                }
            }
        }
        return true;
    }

    // Whether a picture's commands fade it: the last combiner they set (gDPSetCombineMode) takes its alpha from the
    // primitive or environment colour (gDPSetPrimColor, gDPSetEnvColor) and that one's alpha isn't 255 (Mario Party
    // 2's sprites set a primitive colour of 0 that their combiner, the texel's colour and alpha alone, doesn't read).
    // Drawn twice over a line, a faded picture is denser. True where they set no combiner (it was set before them).
    bool faded(const std::vector<Command>& commands) {
        constexpr uint32_t PRIMITIVE = 3, ENVIRONMENT = 5;  // an alpha input of the combiner's
        uint32_t primitive = 0xFF, environment = 0xFF;
        const Command* combine = nullptr;
        for (const Command& c : commands) {
            switch (c.w0 >> 24) {
                case 0xFA:
                    primitive = c.w1 & 0xFF;
                    break;
                case 0xFB:
                    environment = c.w1 & 0xFF;
                    break;
                case 0xFC:
                    combine = &c;
                    break;
            }
        }
        if (combine == nullptr) {
            return true;
        }
        // Its alpha's a, b, c and d for each cycle (gbi.h's G_SETCOMBINE fields).
        const uint32_t inputs[8] = {(combine->w0 >> 12) & 7, (combine->w1 >> 12) & 7, (combine->w0 >> 9) & 7,
                                    (combine->w1 >> 9) & 7,  (combine->w1 >> 21) & 7, (combine->w1 >> 3) & 7,
                                    (combine->w1 >> 18) & 7, combine->w1 & 7};
        for (uint32_t input : inputs) {
            if (((input == PRIMITIVE) && (primitive != 0xFF)) || ((input == ENVIRONMENT) && (environment != 0xFF))) {
                return true;
            }
        }
        return false;
    }

    // How a sprite's strips lie against each other, as a hash: how many draw, each one's tile and the texel its texture
    // coordinates start at, and which of its joins join_strips draws (joins, each strip's with the next). Any two frames
    // that differ in one of them differ in it; one drawn at another scale alone does not. A strip with no area draws
    // nothing and RT64 keeps no rect of it, so it isn't counted: Mario Party 3's text window in its story's opening, 4
    // strips as it grows, the last no rows tall until a game frame gives it one, kept its 4 then, and its first 3,
    // still paired with the frame before's, were drawn between the two sizes over the new one at its full width.
    // A strip at the screen's left edge (x 0) counts the texel at its right edge instead, and one at its top (y 0) the
    // texel at its bottom: the game cuts a picture scrolling off the screen there, and the strip it cuts starts at
    // another texel each game frame while it still meets the next strip at the same one. Mario Party 3's Ridiculous
    // Relay scrolls its scenery behind the race in 40-pixel columns, the first cut at x 0, and counted by its first
    // texel every game frame unpaired it whole, so it stepped at the game's 30 frames a second
    // (n64hub/mario-party-3-recomp#467). With starts or ends every strip counts the texel at that corner, wherever it is.
    enum class Counted { by_edge, starts, ends };
    uint64_t strip_layout(const std::vector<Strip>& strips, const std::vector<int32_t>& joins,
                          Counted counted = Counted::by_edge) {
        uint64_t hash = 14695981039346656037ull;
        for (size_t k = 0; k < strips.size(); k++) {
            if ((strips[k].xh <= strips[k].xl) || (strips[k].yh <= strips[k].yl)) {
                continue;
            }
            const Strip& strip = strips[k];
            int32_t joined = (k < joins.size()) && (joins[k] != 0);
            bool far_s = (counted == Counted::ends) || ((counted == Counted::by_edge) && (strip.xl == 0));
            bool far_t = (counted == Counted::ends) || ((counted == Counted::by_edge) && (strip.yl == 0));
            int32_t s = far_s ? strip.s + (strip.xh - strip.xl) * strip.dsdx / 128 : strip.s;
            int32_t t = far_t ? strip.t + (strip.yh - strip.yl) * strip.dtdy / 128 : strip.t;
            for (int32_t v : {strip.tile, s / TEXEL, t / TEXEL, joined}) {
                hash = (hash ^ (uint32_t)v) * 1099511628211ull;
            }
        }
        return hash;
    }

    // Where a strips picture's strips are (their edges and texture coordinates), as a hash: any two frames that differ
    // in one of them differ in it. With relative, their edges are counted from the first strip's corner, so a picture
    // moved whole, every strip as far, is placed as it was.
    uint64_t placement(const std::vector<Strip>& strips, bool relative = false) {
        int32_t x = relative ? strips[0].xl : 0;
        int32_t y = relative ? strips[0].yl : 0;
        uint64_t hash = 14695981039346656037ull;
        for (const Strip& strip : strips) {
            for (int32_t v : {strip.xl - x, strip.yl - y, strip.xh - x, strip.yh - y, strip.s, strip.t}) {
                hash = (hash ^ (uint32_t)v) * 1099511628211ull;
            }
        }
        return hash;
    }

    // A sprite's strips as scrolled() compares them (joins as strip_layout takes them), each with area.
    std::vector<Laid> lying(const std::vector<Strip>& strips, const std::vector<int32_t>& joins) {
        std::vector<Laid> out;
        for (size_t k = 0; k < strips.size(); k++) {
            const Strip& strip = strips[k];
            if ((strip.xh <= strip.xl) || (strip.yh <= strip.yl)) {
                continue;
            }
            Laid l{strip.image.w1, strip.tile, strip.s, strip.t, (k < joins.size()) && (joins[k] != 0),
                   strip.xl, strip.yl, strip.xl, strip.yl, strip.xh, strip.yh};
            if (strip.xl == 0) {
                l.s += (strip.xh - strip.xl) * strip.dsdx / 128;
                l.x = strip.xh;
            }
            if (strip.yl == 0) {
                l.t += (strip.yh - strip.yl) * strip.dtdy / 128;
                l.y = strip.yh;
            }
            l.s /= TEXEL;
            l.t /= TEXEL;
            out.push_back(l);
        }
        return out;
    }

    // Whether a sprite's strips, drawn at the same scale as the last time (was), only scrolled since (now): each strip
    // drawn both times near where it was (the same picture, tile, corner texel and join, no more than SCROLL_REACH
    // away) kept its size there, within the quarter pixel its sides are rounded to, but for a side at the edge of all
    // its strips drew either time (where the game cuts a picture scrolling on or off the screen), and one did. Each
    // strip may move its own way (a picture's layers scroll at their own speeds), and strips that came or went are left
    // out, as is one drawn the same only far off (a scene that wraps around draws a column gone off at one side again
    // at the other): RT64 pairs each with the frame before's by itself. So Ridiculous Relay's scenery stays paired
    // (strip_layout), its 40-pixel columns drawn 1.15 times as wide in a wide window, 46 pixels or 46.25 as their sides
    // are rounded: held to exactly the same size, it was unpaired in game frames its layout changed in, and stood still
    // in the frames between (n64hub/mario-party-trinity-recomp#334).
    // One whose joins all came back or went since didn't only scroll, wherever its strips are: each strip but the last
    // is then cut a texel short where it was whole, or the other way, and was left out here as one that came, so the
    // last, which never has a join under it, said alone that the sprite had scrolled. RT64 then paired strips cut
    // otherwise with each other, and a sprite's second game frame (its joins' first, join_strips) was torn into bands
    // in the frames between: Mario Party 2's FINISH as it comes up, in the same report.
    bool scrolled(const std::vector<Laid>& was, const std::vector<Laid>& now) {
        if (was.empty() || now.empty() || (was.size() > 512) || (now.size() > 512)) {
            return false;
        }
        auto has_joins = [](const std::vector<Laid>& strips) {
            return std::any_of(strips.begin(), strips.end(), [](const Laid& l) { return l.joined != 0; });
        };
        if (has_joins(was) != has_joins(now)) {
            return false;
        }
        int32_t left = INT32_MAX, top = INT32_MAX, right = INT32_MIN, bottom = INT32_MIN;
        for (const std::vector<Laid>* strips : {&was, &now}) {
            for (const Laid& l : *strips) {
                left = std::min(left, l.xl);
                top = std::min(top, l.yl);
                right = std::max(right, l.xh);
                bottom = std::max(bottom, l.yh);
            }
        }
        auto alike = [](int32_t a, int32_t b) { return std::abs(a - b) <= 1; };
        bool any = false;
        for (const Laid& n : now) {
            bool near = false, kept = false;
            for (const Laid& w : was) {
                if ((n.image != w.image) || (n.tile != w.tile) || (n.s != w.s) || (n.t != w.t) ||
                    (n.joined != w.joined) || (std::abs(n.x - w.x) > SCROLL_REACH) ||
                    (std::abs(n.y - w.y) > SCROLL_REACH)) {
                    continue;
                }
                near = true;
                bool edge_x = (n.xl == left) || (w.xl == left) || (n.xh == right) || (w.xh == right);
                bool edge_y = (n.yl == top) || (w.yl == top) || (n.yh == bottom) || (w.yh == bottom);
                if ((alike(n.xh - n.xl, w.xh - w.xl) || edge_x) && (alike(n.yh - n.yl, w.yh - w.yl) || edge_y)) {
                    kept = true;
                    break;
                }
            }
            if (near && !kept) {
                return false;
            }
            any = any || kept;
        }
        return any;
    }

    // A sprite drawn in more than one strip (key the sprite) with its strips laid otherwise than the last time it was
    // drawn (layout, strip_layout's), or, for a picture behind the scene (laid), with its strips laid otherwise
    // against each other at the same scale or laid otherwise at another, or a strips picture (key its caller's,
    // placed) at another scale or place, has every tile setting of its commands (those at start, as commands holds
    // them) turned the other of two ways that draw the same (unpair_tile), and keeps it while it stays: see the header.
    // A sprite that is no picture and is drawn at another scale stays paired however its strips lie. A nudged sprite
    // (recomp_hud_sprite_nudge) is unpaired by its nudge alone. With turned, its tiles were turned the other way this
    // frame already (a scene mp_hud_rescaled_end unpairs whole, rescaled again), which unpairs it however its strips
    // lie: it keeps the way it was, as turning it again would turn those tiles back.
    // A laid one join_strips overlaps (drawn opaque, each strip going on under the next) is never unpaired by how its
    // strips lie: see the header. Nor is one at the same scale whose strips only scrolled (scrolled(), from its joins,
    // strip_layout's). Nor is one at the screen's left or top edge in one game frame and not in the other whose every
    // strip starts, or ends, at the texel it did (starts and ends): strip_layout counts those there by another corner
    // than elsewhere, so it lay otherwise by that alone. Mario Party's Eternal Star drops a star onto its title from
    // over the screen, 64 pixels a game frame, Donkey Kong's Jungle Adventure's title grows to wider than a 4:3 window,
    // whose left edge uncut_left draws it past, and Peach's Birthday Cake's slides in from that edge: each was held in
    // the frames between where it left or reached the edge (n64hub/mario-party-trinity-recomp#876). Nor is one kept,
    // whose joins join_strips found to lie as the last time and draws over its strips laid whole (layout and joins say
    // how they lie without them, for the next time): see the header.
    void unpair_rescaled(uint8_t* rdram, gpr key, gpr start, std::vector<Command>& commands,
                         const std::vector<Strip>& strips, bool placed = false, bool laid = false,
                         uint64_t layout = 0, bool turned = false, bool overlapped = false,
                         const std::vector<int32_t>* joins = nullptr, bool kept = false) {
        if ((key == 0) || (strips.size() < 2) || (nudges.find(key) != nudges.end())) {
            return;
        }
        uint64_t place = placed ? placement(strips) : (laid ? placement(strips, true) : 0);
        int32_t dsdx = strips[0].dsdx;
        int32_t dtdy = strips[0].dtdy;
        std::vector<Laid> now = (joins != nullptr) ? lying(strips, *joins) : std::vector<Laid>{};
        uint64_t starts = (joins != nullptr) ? strip_layout(strips, *joins, Counted::starts) : 0;
        uint64_t ends = (joins != nullptr) ? strip_layout(strips, *joins, Counted::ends) : 0;
        bool at_edge = std::any_of(strips.begin(), strips.end(), [](const Strip& strip) {
            return (strip.xh > strip.xl) && (strip.yh > strip.yl) && ((strip.xl <= 0) || (strip.yl <= 0));
        });
        auto found = scaled.find(key);
        if (found == scaled.end()) {
            scaled[key] = {dsdx, dtdy, false, place, layout, false, now, starts, ends, at_edge};
            return;
        }
        Scaled& last = found->second;
        bool rescaled = (last.dsdx != dsdx) || (last.dtdy != dtdy);
        bool otherwise;
        if (placed) {
            otherwise = rescaled || (last.placed != place);
        } else if (laid && !rescaled) {
            otherwise = last.placed != place;
        } else if (rescaled && (!laid || (overlapped && last.grown))) {
            otherwise = false;
        } else {
            bool alike = (joins != nullptr) && (at_edge != last.at_edge) &&
                         ((last.starts == starts) || (last.ends == ends));
            otherwise = !kept && (last.layout != layout) && !alike &&
                        (rescaled || (joins == nullptr) || !scrolled(last.lying, now));
        }
        last = {dsdx, dtdy, last.turned != (otherwise && !turned), place, layout,
                laid && overlapped && rescaled, std::move(now), starts, ends, at_edge};
        if (!last.turned) {
            return;
        }
        for (size_t i = 0; i < commands.size(); i++) {
            Command& c = commands[i];
            if ((c.w0 >> 24) != 0xF5) {
                continue;
            }
            // A sprite mp_hud_sprite_unpair_moved marked, of 4-bit colour indices, has its pairing from own_sprite
            // alone, which pairs it only with itself at any scale.
            if (sprite_unpairing && (((c.w0 >> 21) & 7) == FMT_CI) && (((c.w0 >> 19) & 3) == SIZ_4B)) {
                continue;
            }
            unpair_tile(c.w1);
            MEM_W(i * 8 + 4, start) = (int32_t)c.w1;
        }
    }

    // A strip uncut_left drew uncut (its left edge past the screen's, below 0) written again as RT64's extended
    // rectangle in its three commands, as the strip now says: its bottom moved on (join_strips' under) goes in its
    // own field there, where a texture rectangle's low 12 bits of the first word are another field's.
    void write_uncut(uint8_t* rdram, gpr start, std::vector<Command>& commands, const Strip& strip) {
        GfxCommand rect[3];
        gEXTextureRectangle(&rect[0], G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, strip.xl, strip.yl, strip.xh, strip.yh,
                            strip.tile, strip.s, strip.t, strip.dsdx, strip.dtdy);
        for (int c = 0; c < 3; c++) {
            commands[strip.index + c] = {rect[c].values.word0, rect[c].values.word1};
            MEM_W((strip.index + c) * 8, start) = (int32_t)rect[c].values.word0;
            MEM_W((strip.index + c) * 8 + 4, start) = (int32_t)rect[c].values.word1;
        }
    }

    // A picture behind the scene growing or shrinking (join_strips' laid) with each strip the game cut at x 0, its
    // texel there as far into the picture as it cut, drawn uncut from the picture's first texel, its edge as far past
    // the screen's (whole pixels, the game's cut), as RT64's extended rectangle, whose edges are signed (the sprite's
    // start sent a gEXEnable): RT64 pairs a strip at another scale only with one of the same texels at its corners,
    // and the game cuts another texel at x 0 in each game frame. The scissor cuts it where the game did, so the
    // picture is the same. Its strips (and commands, as start holds them) are left as drawn.
    void uncut_left(uint8_t* rdram, gpr start, std::vector<Command>& commands, std::vector<Strip>& strips) {
        for (Strip& strip : strips) {
            if ((strip.xl != 0) || (strip.xh <= 0) || (strip.s <= 0) || (strip.dsdx <= 0)) {
                continue;
            }
            int32_t cut = (int32_t)std::lround((double)strip.s * 128.0 / strip.dsdx);
            if (cut <= 0) {
                continue;
            }
            strip.s -= cut * strip.dsdx / 128;
            strip.xl = -cut;
            write_uncut(rdram, start, commands, strip);
        }
    }

    // A picture's commands with each texture image that starts whole rows into the one set before it (the same format
    // and width) set as that one, and the LoadTiles, tile sizes and texture coordinates after it as many rows on: a
    // picture that loads each strip's rows from row 0 of an image set at the strip's first row (Mario Party 2's Grab
    // Bag) as one image, its strips going on from each other in it (next_rows). Left as they were where any row or
    // coordinate would no longer fit its field, a strip is loaded by a LoadBlock (block_rows reads its image) or drawn
    // with a tile whose size was set before its image (its coordinates count from that size's rows).
    void one_image(std::vector<Command>& commands) {
        std::vector<Command> out = commands;
        Command base{};
        int32_t rows = 0;
        bool sized = false;
        for (Command& c : out) {
            uint32_t op = c.w0 >> 24;
            if (op == 0xFD) {
                uint32_t bytes = ((c.w0 & 0xFFF) + 1) * (4u << ((c.w0 >> 19) & 3)) / 8;
                uint32_t ahead = c.w1 - base.w1;
                if ((base.w0 != 0) && (c.w0 == base.w0) && (c.w1 > base.w1) && (bytes > 0) && (ahead % bytes == 0) &&
                    (ahead / bytes < 0x400)) {
                    rows = (int32_t)(ahead / bytes);
                    c.w1 = base.w1;
                } else {
                    base = c;
                    rows = 0;
                }
                sized = false;
            } else if (rows == 0) {
                continue;
            } else if (op == 0xF3) {
                return;
            } else if ((op == 0xF4) || (op == 0xF2)) {
                // Their first row (ult) and last (lrt), each 10.2 in the low 12 bits of its word.
                uint32_t first = (c.w0 & 0xFFF) + 4 * (uint32_t)rows;
                uint32_t last = (c.w1 & 0xFFF) + 4 * (uint32_t)rows;
                if ((first > 0xFFF) || (last > 0xFFF)) {
                    return;
                }
                c.w0 = (c.w0 & ~0xFFFu) | first;
                c.w1 = (c.w1 & ~0xFFFu) | last;
                sized = sized || (op == 0xF2);
            } else if (op == 0xE1) {
                int32_t t = (int16_t)(c.w1 & 0xFFFF) + rows * TEXEL;
                if (!sized || (t > 0x7FFF)) {
                    return;
                }
                c.w1 = (c.w1 & 0xFFFF0000u) | (uint16_t)t;
            }
        }
        commands = out;
    }

    // The sprite's commands from start to *gfx with each join of its strips drawn from one texture: see the header.
    // Left as they are where no strips join, or where the commands that would replace them don't fit in their place.
    // A sprite growing or shrinking is drawn without joins, and one whose strips lie otherwise than the last time is
    // unpaired from the frame before (unpair_rescaled, by key). lined for a picture drawn behind the scene
    // (mp_hud_view_picture_end), whose strips are read as from one image (one_image) and whose edges are moved onto
    // lines' tops first. overlapped for one of those that is a game's backdrop, opaque, whose strips and joins each go
    // on under the next (mp_hud_view_picture_start). edged for a picture a game draws in its own code
    // (mp_hud_picture_end), whose edges are moved onto lines' tops as a lined one's are, its strips read as drawn.
    // turned for one whose tiles were turned the other way this frame already (unpair_rescaled says how).
    void join_strips(uint8_t* rdram, gpr gfx, gpr start, gpr key, bool lined = false, bool laid = false,
                     bool overlapped = false, bool edged = false, bool turned = false) {
        gpr end = (int32_t)MEM_W(0, gfx);
        if ((start == 0) || (end <= start) || ((end - start) / 8 > SPRITE_COMMANDS)) {
            return;
        }
        int count = (end - start) / 8;
        std::vector<Command> commands(count);
        for (int i = 0; i < count; i++) {
            commands[i] = {(uint32_t)MEM_W(i * 8, start), (uint32_t)MEM_W(i * 8 + 4, start)};
        }
        if (lined) {
            one_image(commands);
        }
        // The texture rectangles, and what each is drawn from.
        std::vector<Strip> strips;
        Command image{}, tiles[8]{}, sizes[8]{}, load{}, palette{}, tlut{}, tlut_load{};
        // The segments the commands set (gSPSegment: G_MOVEWORD at G_MW_SEGMENT, the segment's number by 4).
        uint32_t segments[16]{};
        for (int i = 0; i < count; i++) {
            const Command& c = commands[i];
            switch (c.w0 >> 24) {
                case 0xDB:
                    if ((c.w0 & 0x00FF0000u) == 0x00060000u) {
                        segments[((c.w0 & 0xFFFF) / 4) & 0x0F] = c.w1;
                    }
                    break;
                case 0xFD:
                    image = c;
                    break;
                case 0xF5:
                    tiles[(c.w1 >> 24) & 7] = c;
                    break;
                case 0xF2:
                    sizes[(c.w1 >> 24) & 7] = c;
                    break;
                case 0xF4:
                case 0xF3:
                    load = c;
                    break;
                case 0xF0:
                    load = {};
                    palette = image;
                    tlut = tiles[(c.w1 >> 24) & 7];
                    tlut_load = c;
                    break;
                case 0xE4:
                    if ((i + 2 < count) && ((commands[i + 1].w0 >> 24) == 0xE1) &&
                        ((commands[i + 2].w0 >> 24) == 0xF1)) {
                        Strip strip;
                        strip.index = i;
                        strip.tile = (c.w1 >> 24) & 7;
                        strip.xh = (c.w0 >> 12) & 0xFFF;
                        strip.yh = c.w0 & 0xFFF;
                        strip.xl = (c.w1 >> 12) & 0xFFF;
                        strip.yl = c.w1 & 0xFFF;
                        strip.s = (int16_t)(commands[i + 1].w1 >> 16);
                        strip.t = (int16_t)(commands[i + 1].w1 & 0xFFFF);
                        strip.dsdx = (int16_t)(commands[i + 2].w1 >> 16);
                        strip.dtdy = (int16_t)(commands[i + 2].w1 & 0xFFFF);
                        strip.image = image;
                        strip.load_tile = tiles[(load.w1 >> 24) & 7];
                        strip.own_tile = tiles[strip.tile];
                        strip.load = load;
                        strip.size = sizes[strip.tile];
                        strips.push_back(strip);
                        i += 2;
                    }
                    break;
            }
        }
        if (lined) {
            unpair_rescaled(rdram, key, start, commands, strips, true);
        }
        // A picture behind the scene drawn opaque, every strip under the first (each drawn over the one above it),
        // and not faded, is overlapped as a view backdrop is (see the header).
        if (laid && !overlapped && (strips.size() > 1) && !faded(commands)) {
            overlapped = true;
            for (size_t k = 1; overlapped && (k < strips.size()); k++) {
                overlapped = strip_texels_opaque(rdram, strips[k], palette, tlut, tlut_load, segments);
            }
        }

        // A picture drawn behind the scene (lined) may edge its strips part way down a line: each strip's texture
        // coordinates then start at the line its top is in, up to a texel back from where the one above left off, and
        // no join is drawn there (join_height). Each such edge is moved down onto the next line's top, the strip under
        // it starting that much further into its texture, so the picture goes on across it and the strips join. So is
        // a picture a game draws in its own code (edged): Mario Party 2's Honeycomb Havoc edges every strip three
        // quarters of the way down a line, 4.75 lines and then every 5, each strip's rows drawn a line ahead and its last
        // line past the last row it loaded, one row stretched over that line and a step under it: see the header.
        for (size_t k = 1; (lined || edged) && (k < strips.size()); k++) {
            Strip& a = strips[k - 1];
            Strip& b = strips[k];
            int32_t edge = (b.yl + 3) & ~3;
            if ((a.yh != b.yl) || (a.tile != b.tile) || (a.dtdy != b.dtdy) || (b.dtdy <= 0) || (edge >= b.yh)) {
                continue;
            }
            b.lined = true;
            b.t += ((edge - b.yl) * b.dtdy + 64) / 128;
            b.yl = edge;
            a.yh = edge;
        }

        // Each strip's join with the next: one texel's height, 0 for none.
        std::vector<int32_t> joins(strips.size(), 0);
        bool any = false;
        for (size_t k = 0; k + 1 < strips.size(); k++) {
            joins[k] = join_height(strips[k], strips[k + 1], (k > 0) ? joins[k - 1] : 0);
            any = any || (joins[k] != 0);
        }
        bool over = false;
        if (!lined && (key != 0) && (strips.size() > 1)) {
            // A sprite growing or shrinking, its scale another than the last time it was drawn or the time before, is
            // drawn without joins (see the header), a picture behind the scene too, and so is one drawn for the first
            // time, which may start growing in its next.
            // One that stood still with its joins and now takes its first step of size keeps them, drawn over its
            // strips laid whole, where they are the joins it stood with (the header says why).
            auto found = sprite_steps.find(key);
            bool from_rest = false;
            if (found == sprite_steps.end()) {
                sprite_steps[key] = {strips[0].dsdx, strips[0].dtdy, 1};
            } else if ((found->second.dsdx != strips[0].dsdx) || (found->second.dtdy != strips[0].dtdy)) {
                from_rest = found->second.still >= 2;
                found->second = {strips[0].dsdx, strips[0].dtdy, 0};
            } else if (found->second.still < 2) {
                found->second.still++;
            }
            uint64_t layout = strip_layout(strips, joins);
            auto last = scaled.find(key);
            over = from_rest && any && !laid && !turned && (last != scaled.end()) && (last->second.layout == layout);
            if (over) {
                layout = strip_layout(strips, std::vector<int32_t>(strips.size(), 0));
            } else if (sprite_steps[key].still < 2) {
                std::fill(joins.begin(), joins.end(), 0);
                any = false;
                layout = strip_layout(strips, joins);
                if (laid && (nudges.find(key) == nudges.end())) {
                    uncut_left(rdram, start, commands, strips);
                }
            }
            if (over) {
                std::vector<int32_t> whole(strips.size(), 0);
                unpair_rescaled(rdram, key, start, commands, strips, false, laid, layout, turned, overlapped, &whole,
                                true);
            } else {
                unpair_rescaled(rdram, key, start, commands, strips, false, laid, layout, turned, overlapped, &joins);
            }
        }
        // In an overlapped picture each strip with no join under it goes on a line under the next strip (no further
        // than that one's height), drawn over it: as a picture moves or grows by part of a line, the game rounds each
        // strip's edges to whole lines, so a strip may move a line less than the one under it between game frames, and
        // RT64, sliding each from its place in the frame before, opened a line of what lies behind between them in
        // the frames between (see the header). The strip's rows past its own are its tile's last, clamped, shown only
        // there. A strip uncut_left drew uncut has its bottom in its extended rectangle's own field (write_uncut).
        std::vector<int32_t> under(strips.size(), 0);
        for (size_t k = 0; overlapped && (k + 1 < strips.size()); k++) {
            const Strip& a = strips[k];
            const Strip& b = strips[k + 1];
            if ((joins[k] == 0) && (a.yh == b.yl) && (a.xl == b.xl) && (a.xh == b.xh) && (a.dtdy > 0) && (b.yh > b.yl)) {
                under[k] = std::min({4, b.yh - b.yl, 0xFFF - a.yh});
            }
        }
        if (!any) {
            // Drawn as the game laid them (their edges not moved onto lines' tops), each one's bottom that far on: in
            // its extended rectangle's own field where uncut_left drew it uncut (its left edge below 0).
            for (size_t k = 0; k < strips.size(); k++) {
                if (under[k] == 0) {
                    continue;
                }
                if (strips[k].xl < 0) {
                    strips[k].yh = std::min(strips[k].yh + under[k], 0xFFF);
                    write_uncut(rdram, start, commands, strips[k]);
                    continue;
                }
                Command& c = commands[strips[k].index];
                uint32_t bottom = std::min<uint32_t>((c.w0 & 0xFFF) + (uint32_t)under[k], 0xFFF);
                c.w0 = (c.w0 & ~0xFFFu) | bottom;
                MEM_W(strips[k].index * 8, start) = (int32_t)c.w0;
            }
            return;
        }

        // The commands again, without the syncs (RT64 has no use for them) or a texture image or tile's settings the
        // same as those already set (each strip sets them again), which makes room for the joins.
        std::vector<Command> out;
        out.reserve(count);
        Command set_image{}, set_tiles[8]{};
        size_t next = 0;
        for (int i = 0; i < count; i++) {
            const Command& c = commands[i];
            uint32_t op = c.w0 >> 24;
            if ((op == 0xE6) || (op == 0xE7) || (op == 0xE8)) {
                continue;
            }
            if (op == 0xFD) {
                if (!same(c, set_image)) {
                    out.push_back(c);
                }
                set_image = c;
                continue;
            }
            if (op == 0xF5) {
                Command& set = set_tiles[(c.w1 >> 24) & 7];
                if (!same(c, set)) {
                    out.push_back(c);
                }
                set = c;
                continue;
            }
            if ((next >= strips.size()) || (strips[next].index != i)) {
                out.push_back(c);
                continue;
            }
            // A strip, a texel short at a join above it and one below. Then its join with the next: the two rows each
            // side of it loaded into its tile, drawn a texel up and down from it, from where the strip above leaves off
            // to where the next one starts (join_top, join_step).
            // In an overlapped picture the strip goes on under its join and the join a line under the next strip, each
            // drawn over the one before it, so neither edge between them is one RT64 can move apart: see the header.
            const Strip& strip = strips[next];
            // A sprite's first step of size from rest (over) has its strips laid whole and its joins drawn over them.
            int32_t above = ((next > 0) && !over) ? joins[next - 1] : 0;
            int32_t below = joins[next];
            int32_t strip_bottom = strip.yh - ((overlapped || over) ? 0 : below) + under[next];
            int32_t under_join = overlapped ? 4 : 0;
            const Command& coords = commands[i + 1];
            if (strip_bottom > (strip.yl + above)) {
                out.push_back({(c.w0 & ~0xFFFu) | (uint32_t)strip_bottom, (c.w1 & ~0xFFFu) | (uint32_t)(strip.yl + above)});
                out.push_back({coords.w0, (coords.w1 & 0xFFFF0000u) | (uint16_t)(strip.t + texels_down(above, strip.dtdy))});
                out.push_back(commands[i + 2]);
            }
            if (below != 0) {
                const Strip& under = strips[next + 1];
                // The next strip's coordinates may start part way into its first row (moved onto a line's top), and
                // the join's then go as far into the row under its four, so a LoadTile's takes that row too when the
                // strip loaded five rows or more itself, so TMEM holds them. It takes it at every join of such a
                // strip, the next one's coordinates part way into a row or not: a join's tile one row shorter where
                // they weren't was another tile setting, which RT64 pairs with nothing, so as a picture moved or grew
                // and its edges went on and off whole texels, the joins that changed size were drawn where the game
                // frame has them while the strips beside them slid from the frame before's, and a black line opened
                // between them across the window in the frames between (Bounce 'n' Trounce's tent, #382).
                int32_t row = under.t / TEXEL;
                int32_t last = row + 1;
                if (((strip.load.w0 >> 24) == 0xF4) && (last_row(strip.load) - first_row(strip.load) >= 4)) {
                    last = row + 2;
                }
                out.push_back(join_load(strip, row, last));
                out.push_back(with_rows(strip.size, row - 2, last));
                int32_t join_bottom = std::min(under.yl + below + under_join, 0xFFF);
                out.push_back({(c.w0 & ~0xFFFu) | (uint32_t)join_bottom, (c.w1 & ~0xFFFu) | (uint32_t)(under.yl - below)});
                out.push_back({coords.w0, (coords.w1 & 0xFFFF0000u) | (uint16_t)join_top(strip, under, below)});
                const Command& steps = commands[i + 2];
                out.push_back({steps.w0, (steps.w1 & 0xFFFF0000u) | (uint16_t)join_step(strip, under, below)});
            }
            i += 2;
            next++;
        }
        if ((int)out.size() > count) {
            return;
        }
        for (size_t i = 0; i < out.size(); i++) {
            MEM_W(i * 8, start) = (int32_t)out[i].w0;
            MEM_W(i * 8 + 4, start) = (int32_t)out[i].w1;
        }
        MEM_W(0, gfx) = (int32_t)(start + (gpr)out.size() * 8);
    }

    // A backdrop (a picture from the top of the screen across its width) whose last rows stop up to 8 lines short of
    // its bottom edge has its lowest strips go on to that edge, their texture coordinates stepping as much less a line
    // as they now cover more lines, so they draw the same rows of the picture, none past them.
    void picture_to_bottom(uint8_t* rdram, gpr start, gpr end) {
        constexpr int BOTTOM = SCREEN_H * 4;
        constexpr int SHORT = 8 * 4;
        if ((start == 0) || (end <= start) || ((end - start) / 8 > SPRITE_COMMANDS)) {
            return;
        }
        int count = (end - start) / 8;
        std::vector<Command> commands(count);
        for (int i = 0; i < count; i++) {
            commands[i] = {(uint32_t)MEM_W(i * 8, start), (uint32_t)MEM_W(i * 8 + 4, start)};
        }
        struct Rect {
            int at, top, bottom, left, right, dtdy;
        };
        std::vector<Rect> rects;
        for (int i = 0; i + 2 < count; i++) {
            if (((commands[i].w0 >> 24) == 0xE4) && ((commands[i + 1].w0 >> 24) == 0xE1) &&
                ((commands[i + 2].w0 >> 24) == 0xF1)) {
                rects.push_back({i, (int)(commands[i].w1 & 0xFFF), (int)(commands[i].w0 & 0xFFF),
                                 (int)((commands[i].w1 >> 12) & 0xFFF), (int)((commands[i].w0 >> 12) & 0xFFF),
                                 (int16_t)(commands[i + 2].w1 & 0xFFFF)});
            }
        }
        if (rects.empty()) {
            return;
        }
        int top = BOTTOM, lowest = 0;
        for (const Rect& rect : rects) {
            top = std::min(top, rect.top);
            lowest = std::max(lowest, rect.bottom);
        }
        if ((top > 0) || (lowest >= BOTTOM) || (BOTTOM - lowest > SHORT)) {
            return;
        }
        // The lowest strips, side by side, must reach across the screen.
        int left = SCREEN_W * 4, right = 0;
        for (const Rect& rect : rects) {
            if (rect.bottom == lowest) {
                if ((rect.dtdy <= 0) || (rect.bottom - rect.top < BOTTOM - lowest)) {
                    return;
                }
                left = std::min(left, rect.left);
                right = std::max(right, rect.right);
            }
        }
        if ((left > 0) || (right < SCREEN_W * 4)) {
            return;
        }
        for (const Rect& rect : rects) {
            if (rect.bottom == lowest) {
                int tall = rect.bottom - rect.top;
                int taller = BOTTOM - rect.top;
                int dtdy = (rect.dtdy * tall) / taller;
                MEM_W(rect.at * 8, start) = (int32_t)((commands[rect.at].w0 & ~0xFFFu) | (uint32_t)BOTTOM);
                MEM_W((rect.at + 2) * 8 + 4, start) =
                    (int32_t)((commands[rect.at + 2].w1 & 0xFFFF0000u) | ((uint32_t)dtdy & 0xFFFFu));
            }
        }
    }

    // A picture as wide as the screen moved a few pixels along it (Mario Party 2's Abandon Ship's sky, which follows
    // the camera in its finish shot from x 0 to -6) stops that far short of the screen's other side, where the frame's
    // clear showed: stretched over a wide window, a dark blue band down the window's right edge, through the sea drawn
    // over it. One from one side of the screen whose strips stop up to 8 pixels short of the other has the strips at
    // that end go on to it, their texture coordinates stepping as much less a pixel as they now cover more pixels, so
    // they draw the same columns of the picture, none past them. The strips at that end must cover the picture's whole
    // height, as the strips across it of a picture drawn in rows do. A nudged sprite (recomp_hud_sprite_nudge) isn't
    // passed here: it is one of two copies side by side that meet across the screen between them, and one that came
    // within 8 pixels of a side was widened over the other there, its edge then jumping back as far once it went past.
    void picture_to_sides(uint8_t* rdram, gpr start, gpr end) {
        constexpr int RIGHT = SCREEN_W * 4;
        constexpr int SHORT = 8 * 4;
        if ((start == 0) || (end <= start) || ((end - start) / 8 > SPRITE_COMMANDS)) {
            return;
        }
        int count = (end - start) / 8;
        std::vector<Command> commands(count);
        for (int i = 0; i < count; i++) {
            commands[i] = {(uint32_t)MEM_W(i * 8, start), (uint32_t)MEM_W(i * 8 + 4, start)};
        }
        struct Rect {
            int at, top, bottom, left, right, s, dsdx;
        };
        std::vector<Rect> rects;
        for (int i = 0; i + 2 < count; i++) {
            if (((commands[i].w0 >> 24) == 0xE4) && ((commands[i + 1].w0 >> 24) == 0xE1) &&
                ((commands[i + 2].w0 >> 24) == 0xF1)) {
                rects.push_back({i, (int)(commands[i].w1 & 0xFFF), (int)(commands[i].w0 & 0xFFF),
                                 (int)((commands[i].w1 >> 12) & 0xFFF), (int)((commands[i].w0 >> 12) & 0xFFF),
                                 (int16_t)(commands[i + 1].w1 >> 16), (int16_t)(commands[i + 2].w1 >> 16)});
            }
        }
        if (rects.empty()) {
            return;
        }
        int top = INT32_MAX, bottom = 0, left = INT32_MAX, right = 0;
        for (const Rect& rect : rects) {
            top = std::min(top, rect.top);
            bottom = std::max(bottom, rect.bottom);
            left = std::min(left, rect.left);
            right = std::max(right, rect.right);
        }
        bool to_right = (left <= 0) && (right < RIGHT) && (RIGHT - right <= SHORT);
        bool to_left = (right >= RIGHT) && (left > 0) && (left <= SHORT);
        if (!to_right && !to_left) {
            return;
        }
        int edge = to_right ? right : left;
        int gap = to_right ? (RIGHT - right) : left;
        int high = INT32_MAX, low = 0;
        for (const Rect& rect : rects) {
            if ((to_right ? rect.right : rect.left) == edge) {
                if ((rect.dsdx <= 0) || (rect.right - rect.left < gap)) {
                    return;
                }
                high = std::min(high, rect.top);
                low = std::max(low, rect.bottom);
            }
        }
        if ((high > top) || (low < bottom)) {
            return;
        }
        for (const Rect& rect : rects) {
            if ((to_right ? rect.right : rect.left) != edge) {
                continue;
            }
            int wide = rect.right - rect.left;
            int dsdx = (rect.dsdx * wide) / (wide + gap);
            if (to_right) {
                MEM_W(rect.at * 8, start) =
                    (int32_t)((commands[rect.at].w0 & ~(0xFFFu << 12)) | ((uint32_t)RIGHT << 12));
            } else {
                MEM_W(rect.at * 8 + 4, start) = (int32_t)(commands[rect.at].w1 & ~(0xFFFu << 12));
            }
            MEM_W((rect.at + 2) * 8 + 4, start) =
                (int32_t)((commands[rect.at + 2].w1 & 0xFFFFu) | ((uint32_t)(dsdx & 0xFFFF) << 16));
        }
    }

    // A scissor from the screen's left side that stops up to 8 pixels short of its right, in the commands from start to
    // end, goes on to it, so a picture's strips carried on to the screen's right edge (picture_to_sides) aren't cut
    // there: Mario Party 2's Bowl Over draws its backdrop under a scissor to x 319, its last column a black line down a
    // wide window's right edge, 4 pixels wide at 1280x720, with its strips widened. Whether the last scissor in them was
    // widened, its own words in put_back, for the caller to write it again after them, as the game left it for what it
    // draws next.
    bool scissor_to_side(uint8_t* rdram, gpr start, gpr end, uint32_t put_back[2]) {
        constexpr uint32_t RIGHT = SCREEN_W * 4;
        constexpr uint32_t SHORT = 8 * 4;
        bool widened = false;
        if ((start == 0) || (end <= start) || ((end - start) / 8 > SPRITE_COMMANDS)) {
            return false;
        }
        for (gpr at = start; at < end; at += 8) {
            uint32_t word0 = (uint32_t)MEM_W(0, at);
            uint32_t word1 = (uint32_t)MEM_W(4, at);
            if ((word0 >> 24) != G_SETSCISSOR) {
                continue;
            }
            uint32_t right = (word1 >> 12) & 0xFFF;
            widened = (((word0 >> 12) & 0xFFF) == 0) && (right < RIGHT) && (RIGHT - right <= SHORT);
            if (widened) {
                put_back[0] = word0;
                put_back[1] = word1;
                MEM_W(4, at) = (int32_t)((word1 & ~(0xFFFu << 12)) | (RIGHT << 12));
            }
        }
        return widened;
    }

    // The sprite's commands from start to *gfx moved as its nudge says: each texture rectangle's texels that many
    // quarter pixels right, its texcoord at its left edge back by as many as the quarter pixels cover, its edges where
    // the game put them, but for one the game cut at x 0, drawn uncut past it. A sprite that jumped has its tiles drawn
    // the other way of two that sample the same from now on, as the game set them or unpaired (unpair_tile), so RT64
    // pairs none of its rectangles with the frame before's; and one with a trail (recomp_hud_sprite_trail) is drawn once
    // more after it, as far aside as the trail says, its tiles the way they were, which RT64 pairs with the frame before's.
    void nudge_sprite(uint8_t* rdram, gpr gfx, gpr start, gpr sprite) {
        auto found = nudges.find(sprite);
        gpr end = (int32_t)MEM_W(0, gfx);
        if ((found == nudges.end()) || (start == 0) || (end <= start)) {
            return;
        }
        Nudge& nudge = found->second;
        const uint32_t before = nudge.unpaired;
        const bool trailing = nudge.fresh && nudge.trailing;
        nudge.trailing = false;
        if (nudge.fresh) {
            nudge.fresh = false;
            nudge.unpaired ^= 1;
        }
        // The trail's commands: the sprite's own, each texture rectangle moved aside as RT64's extended one (whose
        // edges are signed, the trail being off the screen), its tiles the way they were before the jump.
        std::vector<Command> trail;
        const int32_t aside = nudge.trail * 4;
        if (trailing) {
            GfxCommand enable[1];
            gEXEnable(&enable[0]);
            trail.push_back({enable[0].values.word0, enable[0].values.word1});
        }
        int count = (end - start) / 8;
        for (int i = 0; i < count; i++) {
            uint32_t w0 = (uint32_t)MEM_W(i * 8, start);
            uint32_t w1 = (uint32_t)MEM_W(i * 8 + 4, start);
            uint32_t op = w0 >> 24;
            if (op == 0xF5) {
                uint32_t unpaired = w1;
                unpair_tile(unpaired);
                if (nudge.unpaired != 0) {
                    MEM_W(i * 8 + 4, start) = (int32_t)unpaired;
                }
                if (trailing) {
                    trail.push_back({w0, (before != 0) ? unpaired : w1});
                }
                continue;
            }
            if ((op != 0xE4) || (i + 2 >= count) ||
                (((uint32_t)MEM_W((i + 1) * 8, start) >> 24) != 0xE1) ||
                (((uint32_t)MEM_W((i + 2) * 8, start) >> 24) != 0xF1)) {
                if (trailing) {
                    trail.push_back({w0, w1});
                }
                continue;
            }
            uint32_t coords = (uint32_t)MEM_W((i + 1) * 8 + 4, start);
            uint32_t steps = (uint32_t)MEM_W((i + 2) * 8 + 4, start);
            int32_t s = (int16_t)(coords >> 16);
            int32_t dsdx = (int16_t)(steps >> 16);
            int32_t ulx = (int32_t)((w1 >> 12) & 0xFFF);
            int32_t lrx = (int32_t)((w0 >> 12) & 0xFFF);
            int32_t left = ulx;
            // One the game cut at x 0, its texel there as far in as it cut, is drawn uncut from its picture's first
            // texel, its edge as far past the screen's as that (whole pixels, the game's cut), as RT64's extended
            // rectangle, whose edges are signed: the same width in every game frame, which RT64 pairs as it pairs the
            // other copy, moving both its edges, rather than one whose left edge holds and whose texels move by the
            // nudge's quarter pixels besides its other edge's whole ones, which it paired only while it was 4 times
            // wider than it moved, and then drew where the game put it while the other copy slid (see the header).
            int32_t cut = 0;
            if ((ulx == 0) && (lrx > 0) && (s > 0) && (dsdx > 0)) {
                cut = (int32_t)std::lround((double)s * 128.0 / dsdx);
            }
            if (cut > 0) {
                left = -cut;
                s -= cut * dsdx / 128;
            }
            // s10.5 by s5.10 a pixel, a quarter of one: 128 times less.
            s -= nudge.quarters * dsdx / 128;
            if (cut > 0) {
                GfxCommand commands[3];
                gEXTextureRectangle(&commands[0], G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, left, (int32_t)(w1 & 0xFFF), lrx,
                                    (int32_t)(w0 & 0xFFF), (w1 >> 24) & 7, s, (int16_t)(coords & 0xFFFF), dsdx,
                                    (int16_t)(steps & 0xFFFF));
                for (int c = 0; c < 3; c++) {
                    MEM_W((i + c) * 8, start) = (int32_t)commands[c].values.word0;
                    MEM_W((i + c) * 8 + 4, start) = (int32_t)commands[c].values.word1;
                }
            } else {
                MEM_W((i + 1) * 8 + 4, start) = (int32_t)((coords & 0xFFFFu) | ((uint32_t)(uint16_t)s << 16));
            }
            if (trailing) {
                GfxCommand commands[3];
                gEXTextureRectangle(&commands[0], G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, left + aside,
                                    (int32_t)(w1 & 0xFFF), lrx + aside, (int32_t)(w0 & 0xFFF), (w1 >> 24) & 7, s,
                                    (int16_t)(coords & 0xFFFF), dsdx, (int16_t)(steps & 0xFFFF));
                for (int c = 0; c < 3; c++) {
                    trail.push_back({commands[c].values.word0, commands[c].values.word1});
                }
            }
            i += 2;
        }
        if (trail.size() <= 1) {
            return;
        }
        for (size_t i = 0; i < trail.size(); i++) {
            MEM_W((int32_t)(i * 8), end) = (int32_t)trail[i].w0;
            MEM_W((int32_t)(i * 8 + 4), end) = (int32_t)trail[i].w1;
        }
        MEM_W(0, gfx) = (int32_t)(end + (gpr)(trail.size() * 8));
    }

    // The sprite's commands from start to *gfx moved right and down as recomp_hud_sprite_lower or
    // mp_hud_sprite_fraction said for this draw: each texture rectangle's left and right edges, and its top and bottom
    // ones (u10.2 all), that many quarter pixels. Whether it was lowered for this draw (by 0 too), so drawn upscaled
    // from its start.
    bool lower_sprite(uint8_t* rdram, gpr gfx, gpr start, gpr sprite) {
        auto found = lowered.find(sprite);
        if (found == lowered.end()) {
            return false;
        }
        const Lower lower = found->second;
        lowered.erase(found);
        gpr end = (int32_t)MEM_W(0, gfx);
        if (((lower.right == 0) && (lower.down == 0)) || (start == 0) || (end <= start)) {
            return true;
        }
        int count = (end - start) / 8;
        for (int i = 0; i < count; i++) {
            uint32_t w0 = (uint32_t)MEM_W(i * 8, start);
            uint32_t op = w0 >> 24;
            if ((op != 0xE4) && (op != 0xE5)) {
                continue;
            }
            uint32_t w1 = (uint32_t)MEM_W(i * 8 + 4, start);
            uint32_t bottom = std::min<uint32_t>((w0 & 0xFFFu) + (uint32_t)lower.down, 0xFFFu);
            uint32_t top = std::min<uint32_t>((w1 & 0xFFFu) + (uint32_t)lower.down, 0xFFFu);
            uint32_t right = std::min<uint32_t>(((w0 >> 12) & 0xFFFu) + (uint32_t)lower.right, 0xFFFu);
            uint32_t left = std::min<uint32_t>(((w1 >> 12) & 0xFFFu) + (uint32_t)lower.right, 0xFFFu);
            MEM_W(i * 8, start) = (int32_t)((w0 & ~0xFFFFFFu) | (right << 12) | bottom);
            MEM_W(i * 8 + 4, start) = (int32_t)((w1 & ~0xFFFFFFu) | (left << 12) | top);
            i += 2;
        }
        return true;
    }

    // The most commands of a sprite own_sprite, a tint or a leapt sprite's unpairing looks at.
    constexpr int MOVED_COMMANDS = 4096;

    // How many pairings own_sprite gives out, from 1, each as many texels its tile sizes move (pairing 0 is a
    // sprite as the game draws it).
    constexpr uint32_t PAIRINGS = 64;
    // When each was last drawn with, in marked sprites drawn (own_count).
    uint64_t own_drawn[PAIRINGS] = {};
    uint64_t own_count = 0;

    // Moves on by texels texels each tile size (gDPSetTileSize) the commands from start to *gfx set for a tile of tiles,
    // and the texture coordinates at the upper left of each texture rectangle (the three commands gSPTextureRectangle
    // and its flipped kin write) drawn with a tile so moved, as far: the RDP samples a rectangle's texel from its
    // coordinate less its tile's upper left (wrapped or clamped from there), so it draws the same, and RT64 pairs a
    // rectangle only with one of the same tile size (see the header: the tile bits the console reads for nothing,
    // which own_sprite sets, it no longer compares). After the span, each tile so moved has
    // its last size set again as the game set it, for whatever the game draws with it next. A tile the game shifts the
    // coordinates of (its shift for s not 0) is left as it is, and the whole span is, if one of tiles's sizes can't be
    // moved (such a shift, or the size or a coordinate past its field) or a rectangle isn't in three commands: one
    // tile moved and another not would sample apart in two-cycle mode.
    void shift_tile_sizes(uint8_t* rdram, gpr gfx, gpr start, uint32_t tiles, uint32_t texels) {
        gpr end = (int32_t)MEM_W(0, gfx);
        if ((texels == 0) || (tiles == 0) || (start == 0) || (end <= start) || ((end - start) / 8 > MOVED_COMMANDS)) {
            return;
        }
        int count = (int)((end - start) / 8);
        // A tile's shift for s as the span last set it (gDPSetTile), -1 before it sets one; whether its size is moved
        // now; and the last size the span set it to, as the game set it.
        int32_t shifts[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
        bool moved[8] = {};
        uint32_t last_w0[8] = {}, last_w1[8] = {};
        const uint32_t size_step = texels * 4;  // 10.2
        const int32_t coord_step = (int32_t)texels * 32;  // s10.5
        std::vector<std::pair<int, uint32_t>> words;  // (word's offset in the span, its new value)
        for (int i = 0; i < count; i++) {
            uint32_t w0 = (uint32_t)MEM_W(i * 8, start);
            uint32_t w1 = (uint32_t)MEM_W(i * 8 + 4, start);
            uint32_t op = w0 >> 24;
            if (op == 0xF5) {
                shifts[(w1 >> 24) & 7] = (int32_t)(w1 & 0xF);
            } else if (op == 0xF2) {
                uint32_t tile = (w1 >> 24) & 7;
                if ((tiles & (1u << tile)) == 0) {
                    continue;
                }
                uint32_t uls = (w0 >> 12) & 0xFFF, lrs = (w1 >> 12) & 0xFFF;
                if ((shifts[tile] != 0) || (uls + size_step > 0xFFF) || (lrs + size_step > 0xFFF)) {
                    return;
                }
                moved[tile] = true;
                last_w0[tile] = w0;
                last_w1[tile] = w1;
                words.push_back({i * 8, (w0 & ~(0xFFFu << 12)) | ((uls + size_step) << 12)});
                words.push_back({i * 8 + 4, (w1 & ~(0xFFFu << 12)) | ((lrs + size_step) << 12)});
            } else if ((op == 0xE4) || (op == 0xE5)) {
                if (!moved[(w1 >> 24) & 7]) {
                    continue;
                }
                if ((i + 2 >= count) || (((uint32_t)MEM_W(i * 8 + 8, start) >> 24) != 0xE1)) {
                    return;
                }
                uint32_t st = (uint32_t)MEM_W(i * 8 + 12, start);
                int32_t s = (int16_t)(st >> 16) + coord_step;
                if (s > INT16_MAX) {
                    return;
                }
                words.push_back({i * 8 + 12, (st & 0xFFFFu) | ((uint32_t)(uint16_t)s << 16)});
                i += 2;
            }
        }
        for (const auto& [offset, word] : words) {
            MEM_W(offset, start) = (int32_t)word;
        }
        GfxCommand commands[8];
        int restored = 0;
        for (uint32_t tile = 0; tile < 8; tile++) {
            if (moved[tile]) {
                commands[restored].values.word0 = last_w0[tile];
                commands[restored].values.word1 = last_w1[tile];
                restored++;
            }
        }
        emit(rdram, gfx, commands, restored);
    }

    // The tiles a span's texture rectangles are drawn with (drawn) and those after them, which two-cycle mode samples
    // too, for shift_tile_sizes: but the load tile (7), which no rectangle of it draws with.
    uint32_t sampled_tiles(uint32_t drawn) {
        return (drawn | ((drawn << 1) & 0x7Fu)) & 0xFFu;
    }

    // Below.
    void flip_drawn_tiles(uint8_t* rdram, gpr start, gpr end, uint32_t key);

    // The sprite's commands from start to *gfx, of a sprite mp_hud_sprite_unpair_moved marked: every tile its texture
    // rectangles are drawn with has its size moved on by the sprite's pairing (shift_tile_sizes) and the pairing's key
    // (own_key), so RT64 pairs its rectangles only with its own of the frame before. It keeps its pairing while the box
    // around its rectangles moves less than its longer side each way between game frames, and takes another when it
    // moves farther or is drawn for the first time. See the header.
    void own_sprite(uint8_t* rdram, gpr gfx, gpr start, gpr sprite) {
        gpr end = (int32_t)MEM_W(0, gfx);
        if ((start == 0) || (end <= start) || ((end - start) / 8 > MOVED_COMMANDS)) {
            return;
        }
        int count = (int)((end - start) / 8);
        // The tiles its texture rectangles (gSPTextureRectangle and its flipped kin) are drawn with, and the box around
        // them, from their corners in 10.2 fixed point: xh and yh in the first word, xl and yl in the second.
        uint32_t drawn = 0;
        int32_t box[4] = { INT32_MAX, INT32_MAX, INT32_MIN, INT32_MIN };
        for (int i = 0; i < count; i++) {
            uint32_t w0 = (uint32_t)MEM_W(i * 8, start);
            if (((w0 >> 24) != 0xE4) && ((w0 >> 24) != 0xE5)) {
                continue;
            }
            uint32_t w1 = (uint32_t)MEM_W(i * 8 + 4, start);
            drawn |= 1u << ((w1 >> 24) & 7);
            box[0] = std::min(box[0], (int32_t)((w1 >> 12) & 0xFFF));
            box[1] = std::min(box[1], (int32_t)(w1 & 0xFFF));
            box[2] = std::max(box[2], (int32_t)((w0 >> 12) & 0xFFF));
            box[3] = std::max(box[3], (int32_t)(w0 & 0xFFF));
        }
        if (drawn == 0) {
            return;
        }
        // Where it is on screen: a sprite reaching past 4:3 has its rectangles moved right by sprite_reach and aligned
        // back as far (reach_align), until it is drawn in 4:3 whole, a game frame each of its sprites leaves at its own
        // x. Mario Party 2's cloud signs that ask how many will play, sliding in from past the left edge, had each
        // icon's box leap back ~120 pixels the frame it stopped reaching, take a new pairing and be paired by RT64 with
        // a look-alike icon of its sign for that frame's first picture.
        if (sprite_reaching && (sprite_moved != 0)) {
            box[0] += reach_back();
            box[2] += reach_back();
        }
        // The box, not each rectangle: a picture drawn in strips is cut into another number of them as it grows or
        // shrinks, and is the same sprite moved as little.
        auto found = own_sprites.find(sprite);
        bool jumped = (found == own_sprites.end());
        // Near where it was, or near where its last step would have taken it: a sprite sliding steadily by more than
        // its longer side a game frame is the same sprite moving on. The step is kept whether it jumped or not, so one
        // that comes in faster keeps its pairing from its second game frame of the slide on. Or moved with the sprite
        // drawn just before it, which kept its own: a sign's icons, drawn after its cloud, set off from rest with it
        // by more than an icon's side.
        int32_t step[2] = {};
        if (!jumped) {
            const Owned& last = found->second;
            int32_t side = std::max(box[2] - box[0], box[3] - box[1]);
            step[0] = box[0] - last.box[0];
            step[1] = box[1] - last.box[1];
            bool near = (std::abs(step[0]) < side) && (std::abs(step[1]) < side);
            bool on = (std::abs(step[0] - last.step[0]) < side) && (std::abs(step[1] - last.step[1]) < side);
            bool led = own_led && (std::abs(step[0] - own_lead[0]) < side) && (std::abs(step[1] - own_lead[1]) < side);
            jumped = !near && !on && !led;
        }
        own_led = !jumped;
        own_lead[0] = step[0];
        own_lead[1] = step[1];
        if (found == own_sprites.end()) {
            found = own_sprites.emplace(sprite, Owned{}).first;
        }
        Owned& own = found->second;
        std::copy(box, box + 4, own.box);
        own.step[0] = step[0];
        own.step[1] = step[1];
        if (jumped) {
            // The pairing drawn with longest ago, of another key than its last one: none that another sprite was drawn
            // with in this game frame or the last, while there are any left.
            uint32_t last = own_key(own.pairing);
            uint32_t oldest = 0;
            for (uint32_t pairing = 1; pairing < PAIRINGS; pairing++) {
                if ((own_key(pairing) != last) && ((oldest == 0) || (own_drawn[pairing] < own_drawn[oldest]))) {
                    oldest = pairing;
                }
            }
            own.pairing = oldest;
        }
        own_drawn[own.pairing] = ++own_count;
        flip_drawn_tiles(rdram, start, end, own_key(own.pairing));
        shift_tile_sizes(rdram, gfx, start, sampled_tiles(drawn), own.pairing);
    }
}

namespace {
    // Turns the bits key of the pair key of every tile the texture rectangles (gSPTextureRectangle and its flipped kin)
    // from start to end are drawn with, in their gDPSetTiles there.
    void flip_drawn_tiles(uint8_t* rdram, gpr start, gpr end, uint32_t key) {
        int count = (int)((end - start) / 8);
        uint32_t drawn = 0;
        for (int i = 0; i < count; i++) {
            uint32_t w0 = (uint32_t)MEM_W(i * 8, start);
            if (((w0 >> 24) == 0xE4) || ((w0 >> 24) == 0xE5)) {
                drawn |= 1u << (((uint32_t)MEM_W(i * 8 + 4, start) >> 24) & 7);
            }
        }
        for (int i = 0; i < count; i++) {
            if (((uint32_t)MEM_W(i * 8, start) >> 24) != 0xF5) {
                continue;
            }
            uint32_t w1 = (uint32_t)MEM_W(i * 8 + 4, start);
            if ((drawn & (1u << ((w1 >> 24) & 7))) == 0) {
                continue;
            }
            MEM_W(i * 8 + 4, start) = (int32_t)(w1 ^ key);
        }
    }

    // A window's tint, its commands from start to end: every tile its texture rectangles are drawn with is turned
    // (flip_drawn_tiles) in every other game frame (a tint drawn again starts the next), all tints the same frame, so
    // RT64 pairs none of a tint's rectangles with one of the frame before. Its texels are all of one colour, so every
    // rectangle of every tint is drawn with the same texels, and that changes nothing it draws; but RT64 paired
    // a strip of one with another strip of the frame before, of the other tint or another row, and in the frames between
    // the game's drew it from its texture coordinates moved between the two's, past the texels it loads: the pause menu's
    // pages, sliding, had strips of their tints missing as wide as they slid in a frame.
    void unpair_tint(uint8_t* rdram, gpr start, gpr end, gpr tint) {
        if (!tints_seen.insert(tint).second) {
            tints_seen.clear();
            tints_seen.insert(tint);
            tints_flipped = !tints_flipped;
            tints_frame++;
        }
        if (!tints_flipped || (start == 0) || (end <= start) || ((end - start) / 8 > MOVED_COMMANDS)) {
            return;
        }
        flip_drawn_tiles(rdram, start, end, KEY_TURNED);
    }

    // Whether a sprite of the window, drawn now, is unpaired from the frame before: in a game frame any of its tints
    // moved in, so it steps with them (see the header). The window's sprites have their tiles turned in every
    // other such frame, in the first one too, and keep the last one's while its tints hold still, so the sprites of a
    // window at rest pair as before. moved says whether its tints moved in this game frame.
    bool window_stepped(Window& window, bool& moved) {
        moved = false;
        for (const Tint& tint : window.tints) {
            moved = moved || ((tint.sprite != 0) && tint.moved);
        }
        if (moved && (window.stepped_frame != tints_frame)) {
            window.stepped_frame = tints_frame;
            window.stepped_flipped = !window.stepped_flipped;
        }
        return window.stepped_flipped;
    }

    // A window's sprite, its commands from start to end, in a game frame window_stepped flips: its tiles turned
    // (flip_drawn_tiles), as a leapt sprite's are.
    void unpair_stepped(uint8_t* rdram, gpr start, gpr end) {
        if ((start == 0) || (end <= start) || ((end - start) / 8 > MOVED_COMMANDS)) {
            return;
        }
        flip_drawn_tiles(rdram, start, end, KEY_LEAPT);
    }

    // A sprite drawn in a game frame a list's cursor leapt in (mp_hud_cursor_at), its commands from start to end:
    // unpaired from the frame before (see the header).
    void unpair_leapt(uint8_t* rdram, gpr start, gpr end) {
        if ((start == 0) || (end <= start) || ((end - start) / 8 > MOVED_COMMANDS)) {
            return;
        }
        flip_drawn_tiles(rdram, start, end, KEY_LEAPT);
    }
}

// mp_hud_sprite_unpair_moved, from a game's hook just before mp_hud_sprite_start: the sprite about to be drawn is
// paired only with itself (see the header).
extern "C" void mp_hud_sprite_unpair_moved(uint8_t* rdram) {
    sprite_unpair_moved = true;
}

// mp_hud_cursor_at(key, row), from a game's hook where a list's cursor is placed: a cursor on another row than the last
// time leapt, and the sprites drawn in this game frame are unpaired from the frame before, their tiles turned if the
// frame before's weren't and back if they were; in a game frame it stays, they are drawn as the frame before's (see the
// header). Calls with no sprite drawn between are one game frame's, which a cursor leaps in once however many say so.
extern "C" void mp_hud_cursor_at(uint8_t* rdram, gpr key, int32_t row) {
    if (leap_drawn) {
        leap_drawn = false;
        leap_was = leap_flipped;
        leap_turned = false;
    }
    auto [found, fresh] = cursor_rows.emplace(key, row);
    if (!fresh && (row != found->second)) {
        leap_flipped = !leap_was;
        leap_turned = true;
    }
    found->second = row;
    if (leap_flipped) {
        leap_unpairing = true;
        leap_seen.clear();
    }
}

// recomp_hud_cursor_at(key, row), a native the patches call: mp_hud_cursor_at.
extern "C" void recomp_hud_cursor_at(uint8_t* rdram, recomp_context* ctx) {
    mp_hud_cursor_at(rdram, (gpr)(int32_t)ctx->r4, (int32_t)ctx->r5);
}

// recomp_hud_sprite_nudge(sprite, quarters, jumped), a native the patches call: the sprite at sprite has its texels
// drawn quarters (0 to 8) quarter pixels right of where the game puts it, and jumped since the last frame (jumped, not
// 0) or not: see the header. It holds until it is called again; a sprite of 0
// forgets every sprite's.
extern "C" void recomp_hud_sprite_nudge(uint8_t* rdram, recomp_context* ctx) {
    gpr sprite = (gpr)(int32_t)ctx->r4;
    if (sprite == 0) {
        nudges.clear();
        return;
    }
    Nudge& nudge = nudges[sprite];
    nudge.quarters = std::clamp((int32_t)ctx->r5, 0, 8);
    nudge.fresh = nudge.fresh || ((int32_t)ctx->r6 != 0);
}

// recomp_hud_sprite_trail(sprite, pixels), a native the patches call: the nudged sprite at sprite, which jumped since
// the last frame (recomp_hud_sprite_nudge), is drawn once more the next time it is, pixels (signed) aside of where the
// game puts it, as it was before it jumped: see the header. A sprite not nudged has none.
extern "C" void recomp_hud_sprite_trail(uint8_t* rdram, recomp_context* ctx) {
    auto found = nudges.find((gpr)(int32_t)ctx->r4);
    if (found == nudges.end()) {
        return;
    }
    found->second.trail = (int32_t)ctx->r5;
    found->second.trailing = true;
}

// recomp_hud_sprite_lower(sprite, quarters), a native the patches call: the sprite at sprite has its texture rectangles
// drawn quarters (0 to 4) quarter pixels below where the game puts them, the next time it is drawn: see the header.
extern "C" void recomp_hud_sprite_lower(uint8_t* rdram, recomp_context* ctx) {
    gpr sprite = (gpr)(int32_t)ctx->r4;
    if (sprite == 0) {
        return;
    }
    lowered[sprite] = Lower{0, std::clamp((int32_t)ctx->r5, 0, 4)};
}

// How many of a sprite's draws it glides on for after the last that moved it (mp_hud_sprite_fraction): half a second
// at 60.
constexpr int32_t GLIDE_STILL = 30;

// The quarter pixels past its whole pixel that a texture rectangle's edge at a float place is: 0 to 3, as the console
// would take a u10.2 edge of it, and 0 for one left of or above the screen's, which the game cuts to it.
static int32_t quarters_past(float place) {
    if (!(place > 0.0f) || (place >= 1024.0f)) {
        return 0;
    }
    return std::clamp((int32_t)((place - (float)(int32_t)place) * 4.0f), 0, 3);
}

// The sprite being drawn, its edges (left, top, right, bottom) in this draw as a game's hook has them, counted for
// whether it glides in its next (see mp_hud_sprite_fraction in the header): its Glide, not yet between whole pixels.
static Glide& glide_seen(const float (&edges)[4]) {
    auto [found, fresh] = glides.emplace(sprite_drawn, Glide());
    Glide& glide = found->second;
    if (fresh) {
        glide.still = GLIDE_STILL;
    } else if (std::memcmp(edges, glide.edges, sizeof(edges)) != 0) {
        glide.still = 0;
    } else if (glide.still < GLIDE_STILL) {
        glide.still++;
    }
    std::memcpy(glide.edges, edges, sizeof(edges));
    glide.between = false;
    return glide;
}

// mp_hud_sprite_fraction(left, top), from a game's hook where it has its sprite's float left and top edges on the
// screen and takes whole pixels of them: whether the sprite glides, for its next draw, and a sprite that glided in its
// last is drawn the quarters between (see the header). The first call of a sprite's draw counts.
extern "C" void mp_hud_sprite_fraction(uint8_t* rdram, float left, float top) {
    if (sprite_placed || (sprite_drawn == 0)) {
        return;
    }
    sprite_placed = true;
    Glide& glide = glide_seen({left, top, 0.0f, 0.0f});
    if (sprite_gliding) {
        const Lower lower{quarters_past(left), quarters_past(top)};
        lowered[sprite_drawn] = lower;
        glide.between = (lower.right != 0) || (lower.down != 0);
    }
}

// mp_hud_sprite_across(left, right), from a game's hook where its sprite manager has the float left and right edges of
// the texture rectangles it is about to draw the sprite's strips as, for mp_hud_sprite_strip (see the header).
extern "C" void mp_hud_sprite_across(uint8_t* rdram, float left, float right) {
    sprite_across[0] = left;
    sprite_across[1] = right;
}

// A texture rectangle's edge the game wrote as field (u10.2) from a float place it took the whole pixel of, at place's
// quarter pixel: as it is where it isn't place's whole pixel (the game cut it at the screen's edge, or it is past the
// 10 bits).
static uint32_t edge_between(uint32_t field, float place) {
    if (!(place > 0.0f) || (place >= 1024.0f) || (field != (((uint32_t)(int32_t)place << 2) & 0xFFFu))) {
        return field;
    }
    return field | (uint32_t)quarters_past(place);
}

// mp_hud_sprite_strip(rect, top, bottom), from a game's hook just after its sprite manager wrote a strip of the sprite
// being drawn as a texture rectangle at rect (its gSPTextureRectangle) from the float edges mp_hud_sprite_across had
// and its own top and bottom, taking whole pixels of them: the sprite's first strip counts for whether it glides, as
// mp_hud_sprite_fraction's edges do, and a gliding one has each strip's four edges placed at their own quarter pixels
// (see the header).
extern "C" void mp_hud_sprite_strip(uint8_t* rdram, gpr rect, float top, float bottom) {
    if ((sprite_drawn == 0) || std::isnan(sprite_across[0]) || std::isnan(sprite_across[1])) {
        return;
    }
    uint32_t w0 = (uint32_t)MEM_W(0, rect);
    if ((w0 >> 24) != 0xE4) {
        return;
    }
    Glide* glide = nullptr;
    if (!sprite_placed) {
        sprite_placed = true;
        glide = &glide_seen({sprite_across[0], top, sprite_across[1], bottom});
    }
    if (!sprite_gliding || (nudges.count(sprite_drawn) != 0)) {
        return;
    }
    if (glide == nullptr) {
        auto found = glides.find(sprite_drawn);
        glide = (found != glides.end()) ? &found->second : nullptr;
    }
    uint32_t w1 = (uint32_t)MEM_W(4, rect);
    const uint32_t right = edge_between((w0 >> 12) & 0xFFFu, sprite_across[1]);
    const uint32_t lower = edge_between(w0 & 0xFFFu, bottom);
    const uint32_t left = edge_between((w1 >> 12) & 0xFFFu, sprite_across[0]);
    const uint32_t upper = edge_between(w1 & 0xFFFu, top);
    MEM_W(0, rect) = (int32_t)((w0 & ~0xFFFFFFu) | (right << 12) | lower);
    MEM_W(4, rect) = (int32_t)((w1 & ~0xFFFFFFu) | (left << 12) | upper);
    if ((glide != nullptr) && (((right | lower | left | upper) & 3u) != 0)) {
        glide->between = true;
    }
}

// recomp_hud_sprite_zoom(sprite, zoom), a native the patches call, its float in a1 (o32's place for a float after a
// pointer): the sprite at sprite has its texture rectangles zoomed about the screen's centre by zoom each time it is
// drawn, none for 1 or less: see the header. A sprite of 0 forgets every sprite's.
extern "C" void recomp_hud_sprite_zoom(uint8_t* rdram, recomp_context* ctx) {
    gpr sprite = (gpr)(int32_t)ctx->r4;
    union {
        uint32_t u;
        float f;
    } zoom_bits;
    zoom_bits.u = (uint32_t)ctx->r5;
    float zoom = zoom_bits.f;
    if (sprite == 0) {
        zooms.clear();
    } else if (zoom > 1.0f) {
        zooms[sprite] = zoom;
    } else {
        zooms.erase(sprite);
    }
}

namespace {
    // How much a scene zoomed whole (recomp_hud_scene_zoom) is zoomed now: the window's aspect over 4:3, up to its
    // widest, 0 for none; 1 for one held whole at 4:3 (a widest of 4:3 itself), whose picture's pattern still goes on
    // to the window's sides.
    float scene_zoom() {
        if (std::fabs(scene_widest - 4.0f / 3.0f) < 0.001f) {
            return 1.0f;
        }
        if (scene_widest <= 4.0f / 3.0f) {
            return 0.0f;
        }
        float zoom = std::min(picture_aspect(), scene_widest) / (4.0f / 3.0f);
        return (zoom > 1.0f) ? zoom : 0.0f;
    }
}

// recomp_hud_scene_zoom(widest), a native the patches call, its float in f12: see the header.
extern "C" void recomp_hud_scene_zoom(uint8_t* rdram, recomp_context* ctx) {
    scene_widest = ctx->f12.fl;
    scene_patch_count = 0;
    scene_soft_count = 0;
    patched_rows = patched_x = patched_y = 0.0f;
    patched_scale = 1.0f;
    scene_shade_dark = 0.0f;
}

// recomp_hud_scene_pattern(width), a native the patches call, its int in a0, the pattern's width in pixels of the 4:3
// screen: see the header.
extern "C" void recomp_hud_scene_pattern(uint8_t* rdram, recomp_context* ctx) {
    scene_pattern = std::clamp((int32_t)ctx->r4, 0, SCREEN_W / 2) * 4;
    scene_mirror = false;
    scene_floor_top = 0;
}

// recomp_hud_scene_sides(mirror, floor_top, floor_rows, floor_lists), a native the patches call after
// recomp_hud_scene_pattern, its ints in a0 to a3: see the header.
extern "C" void recomp_hud_scene_sides(uint8_t* rdram, recomp_context* ctx) {
    scene_mirror = ((int32_t)ctx->r4 != 0);
    scene_floor_rows = ctx->r6;
    scene_floor_lists = ctx->r7;
    int32_t top = (int32_t)ctx->r5;
    scene_floor_top = ((top > 0) && (top < SCREEN_H) && (scene_floor_rows != 0) && (scene_floor_lists != 0)) ? top : 0;
}

// recomp_hud_scene_patches(patches, count, lists, commands), a native the patches call after recomp_hud_scene_zoom, its
// arguments in a0 to a3: a table of count patches (ScenePatch), and PATCH_LISTS lists of commands commands each: see
// the header.
extern "C" void recomp_hud_scene_patches(uint8_t* rdram, recomp_context* ctx) {
    scene_patches = ctx->r4;
    scene_patch_lists = ctx->r6;
    scene_patch_commands = (int32_t)ctx->r7;
    bool any = (scene_patches != 0) && (scene_patch_lists != 0) && (scene_patch_commands > 1);
    scene_patch_count = any ? std::max((int32_t)ctx->r5, 0) : 0;
}

// recomp_hud_scene_soft_patches(patches, count, rows), a native the patches call after recomp_hud_scene_patches, its
// arguments in a0 to a2: a table of count pieces (SoftPatch) of the scene's picture of that many rows: see the header.
extern "C" void recomp_hud_scene_soft_patches(uint8_t* rdram, recomp_context* ctx) {
    scene_soft = ctx->r4;
    scene_soft_rows = (float)(int32_t)ctx->r6;
    bool any = (scene_soft != 0) && (scene_patch_lists != 0) && (scene_patch_commands > 1);
    scene_soft_count = any ? std::max((int32_t)ctx->r5, 0) : 0;
}

// recomp_hud_scene_shade(width, dark), a native the patches call after recomp_hud_scene_patches, its floats in f12 and
// f14: how far past the 4:3 screen's sides, in its pixels, the shade is darkest, and how dark it is there, 0 to 1: see
// the header.
extern "C" void recomp_hud_scene_shade(uint8_t* rdram, recomp_context* ctx) {
    scene_shade_width = std::clamp(ctx->f12.fl, 1.0f, SHADE_MOST);
    scene_shade_dark = ((scene_patch_count > 0) || (scene_soft_count > 0)) ? std::clamp(ctx->f14.fl, 0.0f, 1.0f) : 0.0f;
}

extern "C" void mp_hud_patches_picture(uint8_t* rdram, float rows, float x, float y, float scale) {
    patched_rows = rows;
    patched_x = x;
    patched_y = y;
    patched_scale = (scale > 0.0f) ? scale : 1.0f;
}

// recomp_hud_scene_centre(line), a native the patches call, its int in a0, a line of the 4:3 screen (0 for its middle):
// see the header.
extern "C" void recomp_hud_scene_centre(uint8_t* rdram, recomp_context* ctx) {
    int32_t line = (int32_t)ctx->r4;
    scene_centre = ((line > 0) && (line < SCREEN_H)) ? line * 4 : SCREEN_H * 2;
}

// recomp_hud_scene_pieces(on), a native the patches call, its int in a0 (0 for off): see the header.
extern "C" void recomp_hud_scene_pieces(uint8_t* rdram, recomp_context* ctx) {
    scene_pieces = ((int32_t)ctx->r4 != 0);
    piece_shift_now = 0;
}

// recomp_hud_panels_kept(on), a native the patches call, its int in a0 (0 for off): see the header.
extern "C" void recomp_hud_panels_kept(uint8_t* rdram, recomp_context* ctx) {
    panels_kept = ((int32_t)ctx->r4 != 0);
}

// The line a piece of a scene zoomed in pieces, rows top to bottom in quarter pixels, is zoomed about: its middle while
// it is half the screen or less, its top once it is the whole screen, and between them as it grows, so the piece of the
// team that won, grown over the other's to the whole screen, keeps 4:3's top: Picking Panic's winners jump that high
// (n64hub/mario-party-3-recomp#477). The game's patch zooms its cameras' pieces about the same line.
static int32_t piece_centre(int32_t top, int32_t bottom) {
    int32_t height = bottom - top;
    int32_t past = std::clamp(SCREEN_H * 4 - height, 0, SCREEN_H * 2);
    return top + (height * past) / (SCREEN_H * 4);
}

// How many quarter pixels lower than the game puts them the sprites outside a scene's zoom are drawn when the tallest
// piece of the scene, zoomed by zoom, has rows top to bottom (quarter pixels): none while it is half the screen or less,
// and as it grows to the whole screen, up to as far as that piece's zoom moves its picture from where a zoom about the
// screen's middle has it. Picking Panic's winners' names and WON!, drawn over the winners' piece grown to the whole
// screen, stay where 4:3 has them on the winners, who are 40 rows lower than about the middle (piece_centre).
static int32_t piece_shift(int32_t top, int32_t bottom, float zoom) {
    int32_t grown = std::clamp(bottom - top - SCREEN_H * 2, 0, SCREEN_H * 2);
    float moved = (float)(SCREEN_H * 2 - piece_centre(top, bottom)) * (zoom - 1.0f);
    return (int32_t)std::lround(moved * (float)grown / (float)(SCREEN_H * 2));
}

// mp_hud_sprite_piece_float(y): the sprite mp_hud_sprite_start began, its y a float at y, is drawn piece_shift's
// quarter pixels lower in a scene zoomed in pieces (recomp_hud_scene_pieces) if it is outside the zoom (neither zoomed
// nor a picture), its y put back at its end. After mp_hud_sprite_start.
extern "C" void mp_hud_sprite_piece_float(uint8_t* rdram, gpr y) {
    if (!scene_pieces || (piece_shift_now == 0) || (sprite_zoom > 0.0f) || sprite_picture || (piece_y_field != 0)) {
        return;
    }
    piece_y_field = y;
    piece_y_kept = (uint32_t)MEM_W(0, y);
    MEM_W(0, y) = (int32_t)float_word(word_float(piece_y_kept) + (float)piece_shift_now / 4.0f);
}

extern "C" void mp_hud_sprite_behind(uint8_t* rdram, int32_t behind) {
    sprite_behind = behind != 0;
}

extern "C" void mp_hud_sprite_held(uint8_t* rdram, int32_t held) {
    sprite_held = held != 0;
}

namespace {
    // The commands the sprite being drawn opened with (its alignment, scissor or aspect) in the list whose pointer is at
    // sprite_open_gfx (0 for none): from sprite_open_at up to sprite_open_end, where the list went on after them.
    gpr sprite_open_gfx = 0;
    gpr sprite_open_at = 0;
    gpr sprite_open_end = 0;
    // Whether the sprite being drawn drew nothing after the commands it opened with, from mp_hud_sprite_end.
    bool sprite_empty = false;
}

// Writes the commands a sprite opens with, after any it opened with already.
static void open_emit(uint8_t* rdram, gpr gfx, const GfxCommand* commands, int count) {
    gpr at = (int32_t)MEM_W(0, gfx);
    if ((sprite_open_gfx != gfx) || (sprite_open_end != at)) {
        sprite_open_gfx = gfx;
        sprite_open_at = at;
    }
    emit(rdram, gfx, commands, count);
    sprite_open_end = (int32_t)MEM_W(0, gfx);
    if (at == sprite_body) {
        sprite_body = sprite_open_end;
    }
}

// Writes the commands a sprite closes with, or, for one that drew nothing, takes back those it opened with instead: the
// sprite manager calls the function that draws one for sprites it then draws nothing of (Mario Party 3's Mini-Game
// Records, 237 a frame), and each one's 10 commands (a reaching sprite's) ran the game's display list past its end into
// the game's heap, which crashed the game as the records came up.
static void close_emit(uint8_t* rdram, gpr gfx, const GfxCommand* commands, int count) {
    if (sprite_empty) {
        MEM_W(0, gfx) = (int32_t)sprite_open_at;
        return;
    }
    emit(rdram, gfx, commands, count);
}

// The sprite being drawn reaches: how far mp_hud_sprite_reach moves its x.
static void reach_far() {
    sprite_reaching = true;
    const int32_t reach = reach_past_4x3();
    sprite_reach = (reach > 0) ? std::min(reach + REACH_SPARE, REACH_MOST) : 0;
}

// A sprite drawn where it is, under a scissor of the whole window, mp_hud_sprite_reach moving its x as far as the window
// reaches past 4:3 and REACH_SPARE more, so the game's own code doesn't cut it off at 4:3's edges, nor drop it at the
// window's. The scissor is placed from the screen's centre (scissor_whole_window), since one aligned to the window's
// edges reaches only the HUD's aspect's: Mini-Game Land's apples, in a 17:9 window, were cut off at 16:9's edges. Any
// scissor the game sets itself while it draws is still aligned to the window's edges.
static void reach_start(uint8_t* rdram, gpr gfx) {
    reach_far();
    // A window's sprite keeps the scissor to its tints it opened with.
    if (sprite_clipped) {
        return;
    }
    GfxCommand commands[6];
    gEXEnable(&commands[0]);
    scissor_to_window(&commands[1]);
    scissor_whole_window(&commands[4]);
    open_emit(rdram, gfx, commands, 6);
}

// mp_hud_sprite_scissor(rdram, at): the game's own scissor for the sprite being drawn (its group's clip rectangle) is
// the command at at, which the game's code has written there after mp_hud_sprite_start: for a reaching sprite whose
// scissor is the screen's whole width, or a zoomed one's (recomp_hud_sprite_zoom), a scissor of the whole window
// (scissor_whole_window) is written after it, as reach_start's own is, and the place after those returned. Aligned to
// the window's edges (reach_start's scissor_to_window), the game's own stopped at the HUD's aspect's edges: Mario's
// Puzzle Party's large sky cloud, in a 4096x2160 window, ended in a straight cut at 16:9's left edge, the sky going on
// past it. A narrower scissor, a clip the game meant, is kept as it is.
extern "C" gpr mp_hud_sprite_scissor(uint8_t* rdram, gpr at) {
    if ((sprite_zoom <= 0.0f) && (!sprite_reaching || sprite_clipped)) {
        return at;
    }
    const uint32_t word0 = (uint32_t)MEM_W(0, at);
    const uint32_t word1 = (uint32_t)MEM_W(4, at);
    const int32_t left = (int32_t)((word0 >> 12) & 0xFFF);
    const int32_t right = (int32_t)((word1 >> 12) & 0xFFF);
    if (((word0 >> 24) != G_SETSCISSOR) || (left > 0) || (right < SCREEN_W * 4)) {
        return at;
    }
    GfxCommand commands[2];
    scissor_whole_window(commands);
    for (int i = 0; i < 2; i++) {
        MEM_W(8 + i * 8, at) = commands[i].values.word0;
        MEM_W(12 + i * 8, at) = commands[i].values.word1;
    }
    return at + 16;
}

// Whether a sprite at x, as wide as width, reaches past 4:3's edges: anywhere from x less its width to x plus it, so
// whether the game draws it from its left edge or its middle.
static bool reaches_past_4x3(float x, float width) {
    return ((x - width) < 0.0f) || ((x + width) > SCREEN_W);
}

extern "C" void mp_hud_sprite_start(uint8_t* rdram, gpr gfx, gpr sprite) {
    put_back_fields(rdram);
    sprite_start = (int32_t)MEM_W(0, gfx);
    sprite_body = sprite_start;
    sprite_open_gfx = 0;
    sprite_drawn = sprite;
    // A sprite that glided in its last draw (mp_hud_sprite_fraction) is placed between whole pixels in this one.
    auto glide = glides.find(sprite);
    sprite_gliding = (glide != glides.end()) && ((glide->second.still < GLIDE_STILL) || glide->second.between);
    sprite_placed = false;
    sprite_across[0] = NAN;
    sprite_across[1] = NAN;
    if (sprite_gliding && (lowered.count(sprite) == 0)) {
        lowered[sprite] = Lower();
    }
    // A sprite lowered for this draw (recomp_hud_sprite_lower) is drawn upscaled, to its end: RT64 samples a texture
    // rectangle drawn a texel a pixel (not upscaled) on the screen's grid of the console's pixels, wherever its
    // quarter-pixel edges are, so its picture stepped a whole pixel at a time all the same.
    if (lowered.count(sprite) != 0) {
        GfxCommand commands[2];
        gEXEnable(&commands[0]);
        gEXForceUpscale2D(&commands[1], 1);
        open_emit(rdram, gfx, commands, 2);
    } else if (nudges.count(sprite) != 0) {
        // A nudged one may have a rectangle the game cut at x 0 drawn uncut, as RT64's extended one (nudge_sprite).
        GfxCommand commands[1];
        gEXEnable(&commands[0]);
        open_emit(rdram, gfx, commands, 1);
    }
    sprite_unpairing = sprite_unpair_moved;
    sprite_unpair_moved = false;
    sprite_leapt = false;
    sprite_panel_key = 0;
    leap_drawn = true;
    if (leap_unpairing) {
        if (leap_seen.insert(sprite).second) {
            sprite_leapt = true;
        } else {
            // A game frame with no call: its sprites are drawn as they are, the next leap's turned.
            leap_unpairing = false;
            leap_seen.clear();
            leap_flipped = false;
        }
    }
    sprite_reach_pending = false;
    sprite_out = 0;
    // A picture as wide as the screen: never a panel's, which is a third of it.
    float width = sprite_width;
    sprite_width = 0.0f;
    sprite_reach_width = width;
    // Drawn larger than its picture (mp_hud_sprite_scale): never a picture behind the scene by its width alone, unless
    // its picture is as wide as the screen before it is scaled (a picture of the whole screen zoomed in). A 4:3 picture
    // keeps one to 4:3 all the same, and one that rounds out to the screen's width: RT64 would stretch it.
    float screen_wide = picture_4x3 ? (SCREEN_W - 2.0f) : SCREEN_W;
    float height = sprite_height;
    sprite_height = 0.0f;
    sprite_drawn_height = height;
    // A picture blown up over the whole screen, both ways, is a backdrop behind the scene, stretched over the window as
    // one as wide as the screen is: Mario Party 3's board pause screen dims the board with an 8 by 8 picture at 40 by 30
    // times its size, and Water Whirled's underwater bubbles are a small picture blown up behind the pool. Kept to 4:3
    // as enlarged ones, the dim covered only the 4:3 middle, the board bright at the window's sides (Trinity #96), and
    // the bubbles stopped at 4:3's edges, black past them (MP3 #380). A sprite that grows past the screen as it comes
    // in stays short of its height: the board title card, 120 rows, is 192 at its 1.6 overshoot.
    // One a game's hook holds (mp_hud_sprite_held) is kept to 4:3 as an enlarged one is, whatever its scale.
    bool held = sprite_held;
    sprite_held = false;
    bool fill = !held && (sprite_scale > 1.0f) && (width >= screen_wide) && (height >= SCREEN_H);
    bool enlarged = !mp_display_list::picture_is_4x3() &&
                    (held || ((sprite_scale > 1.0f) && (width / sprite_scale < screen_wide - 0.5f) && !fill));
    sprite_scale = 0.0f;
    bool at = sprite_at;
    sprite_at = false;
    // A sprite drawn in a box: one on the screen that reaches its side (or past it: Desert Dash's right sky's box ends
    // at 321, its zoom's sky's is -240 to 560) is a picture, and any other's reach is from its box. One half the screen
    // wide and as tall as it is a half's picture too, wherever it is (a menu's half-page sliding with it).
    sprite_boxed = sprite_box;
    sprite_box = false;
    bool box_picture = sprite_boxed && (box_left < SCREEN_W) && (box_right > 0.0f) &&
                       ((box_left <= 0.0f) || (box_right >= SCREEN_W));
    sprite_picture = (((width >= screen_wide) || box_picture) && !enlarged) || ((width == HALF) && (height >= SCREEN_H));
    sprite_front = false;
    sprite_sides = false;
    picture_tint = 0;
    gpr texels = sprite_texels;
    int32_t texel_bytes = sprite_texel_bytes;
    sprite_texels = 0;
    sprite_texel_bytes = 0;
    // One zoomed with the picture behind it (recomp_hud_sprite_zoom) is zoomed at its end, and nothing else.
    auto zoom = zooms.find(sprite);
    sprite_zoom = (zoom != zooms.end()) ? zoom->second : 0.0f;
    // One as wide as the screen, or drawn behind the 3D, in a scene zoomed whole (recomp_hud_scene_zoom) is zoomed with
    // it.
    bool behind = sprite_behind;
    sprite_behind = false;
    // One half the screen wide and as tall as it is a piece of a zoomed scene's picture, unless it is of one colour (a
    // window's tint): see the header.
    bool scene_piece = (scene_zoom() > 0.0f) && (width == HALF) && (height >= SCREEN_H) &&
                       !((texels != 0) && one_colour(rdram, texels, texel_bytes));
    if ((sprite_zoom <= 0.0f) && ((sprite_picture && !box_picture && (width >= SCREEN_W - 2.0f)) || behind || scene_piece)) {
        sprite_zoom = scene_zoom();
    }
    if (sprite_zoom > 0.0f) {
        sprite_picture = false;
        return;
    }
    Window* window = nullptr;
    if (!picture_4x3 && (group_slots > 0)) {
        // A picture of one colour (a window's tint) makes its group a window: only the tint is stretched over the
        // window, and where the game draws it is kept at its end. The window's other sprites, its other pictures (its
        // text) among them, are drawn in the 4:3 middle where the game puts them, in line with each other, and cut to
        // where its tints are stretched to: none of a page the game slides in or out, or parks off the screen beside the
        // one shown, is drawn in the window's sides past its own tint, over the other page's.
        if (sprite_picture && (texels != 0) && one_colour(rdram, texels, texel_bytes)) {
            gpr group = group_of(rdram, sprite);
            if (group != 0) {
                mark_window(group, sprite);
                picture_tint = sprite;
            }
        } else {
            window = window_of(rdram, sprite);
        }
    }
    float tint_left = 0.0f, tint_right = 0.0f;
    if ((window != nullptr) && tinted_across(*window, tint_left, tint_right)) {
        // A scissor from the tints' left edge to their right, stretched as they are: from a fraction of the window to
        // another, as the whole screen's is from its left edge (0) to its right (G_EX_ORIGIN_RIGHT).
        sprite_picture = false;
        sprite_clipped = true;
        sprite_stepped = window_stepped(*window, sprite_step_moved);
        uint16_t left = (uint16_t)std::lround(G_EX_ORIGIN_RIGHT * tint_left / SCREEN_W);
        uint16_t right = (uint16_t)std::lround(G_EX_ORIGIN_RIGHT * tint_right / SCREEN_W);
        GfxCommand commands[5];
        gEXEnable(&commands[0]);
        gEXSetScissorAlign(&commands[1], left, right, 0, 0, -SCREEN_W, 0, 0, 0, SCREEN_W, SCREEN_H);
        whole_screen(&commands[4]);
        open_emit(rdram, gfx, commands, 5);
        // One reaching past 4:3's edges reaches as any other sprite in the middle does (below), its x moved so that the
        // game draws it whole rather than cut off at the screen's left edge, under that scissor still: a page sliding
        // in from the left had its text cut off at 4:3's left edge, inside its own tint, "ck" of Minus Block.
        if (sprite_boxed) {
            if ((box_left < 0.0f) || (box_right > SCREEN_W)) {
                reach_start(rdram, gfx);
            }
        } else if ((width <= 0.0f) || (at && reaches_past_4x3(sprite_x, width))) {
            reach_start(rdram, gfx);
        } else if (!at) {
            sprite_reach_pending = true;
        }
        return;
    }
    sprite_front = front_pictures && !picture_4x3 && sprite_picture && (width >= SCREEN_W);
    sprite_sides = picture_4x3 && (picture_sides == SIDES_CARRIED) && sprite_picture && (width >= SCREEN_W);
    if (sprite_picture) {
        GfxCommand commands[2];
        gEXEnable(&commands[0]);
        gEXSetRectAspect(&commands[1],
                         (picture_4x3 || sprite_front) ? G_EX_ASPECT_ADJUST : G_EX_ASPECT_STRETCH);
        open_emit(rdram, gfx, commands, 2);
        return;
    }
    // One drawn larger than its picture and as wide as the screen is kept to 4:3 (see the header), RT64 stretching by
    // itself a rectangle that covers the screen's width.
    sprite_enlarged = enlarged && (width >= screen_wide);
    if (sprite_enlarged) {
        GfxCommand commands[2];
        gEXEnable(&commands[0]);
        gEXSetRectAspect(&commands[1], G_EX_ASPECT_ADJUST);
        open_emit(rdram, gfx, commands, 2);
    }

    // A message's letter, drawn in the 4:3 middle under a scissor of the whole window.
    if (!picture_4x3 && is_message(rdram, sprite)) {
        reach_start(rdram, gfx);
        return;
    }

    // A piece of the bar, stretched over the window as a picture, under a scissor of the whole window. In a picture that
    // stops short of the window's edges the bar stays 4:3, with what is over it.
    OnBar with_bar = (picture_4x3 || (picture_short_half() > 0.0f)) ? OnBar::Off : on_bar(rdram, sprite);
    if (with_bar == OnBar::Piece) {
        sprite_bar = true;
        if (bar_float && (width > 0.0f)) {
            // A piece starting near the screen's left edge or stopping near its right: from or to it, as much wider as
            // it was in from it (Sky Pilots' last tile, 8 short of the right edge), the same about its centre.
            float x = word_float(MEM_W(FLOAT_SPRITE_X, sprite));
            float left = x - width / 2.0f;
            float right = x + width / 2.0f;
            float from = ((left > 0.0f) && (left < BAR_GAP)) ? 0.0f : left;
            float to = ((right < SCREEN_W) && (right > SCREEN_W - BAR_GAP)) ? (float)SCREEN_W : right;
            if ((from != left) || (to != right)) {
                bar_moved = sprite;
                bar_x = MEM_W(FLOAT_SPRITE_X, sprite);
                bar_scale = MEM_W(FLOAT_SPRITE_SCALE_X, sprite);
                MEM_W(FLOAT_SPRITE_X, sprite) = float_word((from + to) / 2.0f);
                MEM_W(FLOAT_SPRITE_SCALE_X, sprite) = float_word(word_float(bar_scale) * (to - from) / width);
            }
        } else {
            // A piece starting near the screen's left edge: from it, as much wider as it was in from it.
            int16_t x = (int16_t)MEM_H(SPRITE_X, sprite);
            if ((x > 0) && (x < BAR_GAP) && (width > 0.0f)) {
                bar_moved = sprite;
                bar_x = (uint16_t)x;
                bar_scale = MEM_W(SPRITE_SCALE_X, sprite);
                MEM_H(SPRITE_X, sprite) = 0;
                MEM_W(SPRITE_SCALE_X, sprite) = float_word(word_float(bar_scale) * (x + width) / width);
            }
        }
        GfxCommand commands[6];
        gEXEnable(&commands[0]);
        gEXSetRectAspect(&commands[1], G_EX_ASPECT_STRETCH);
        scissor_to_window(&commands[2]);
        whole_screen(&commands[5]);
        open_emit(rdram, gfx, commands, 6);
        return;
    }

    // A panel's sprite follows its corner even while the picture is 4:3, and is aligned only when it isn't. Its item,
    // and the hand that carries it, are as far in as the panel or as far as the item is carried, whichever is further:
    // or where a game's hook says it is, an item the board has moved as moved_fraction says, and the hand as its item.
    bool hand = false;
    int panel = panel_of(rdram, sprite, hand);
    float fraction = 0.5f;
    if (panel >= 0) {
        Panel& owner = panels[panel];
        float in = eased_in(rdram, owner, sprite);
        if (!hand) {
            owner.in = in;
            sprite_panel_key = panel_key(rdram, owner, sprite);
        }
        const Moved* item = (at || hand) ? moved_item(owner, hand ? owner.item : sprite) : nullptr;
        if (at && !hand && (item != nullptr)) {
            float x = mem_f32(rdram, item->place);
            float y = mem_f32(rdram, item->place + 4);
            fraction = moved_fraction(rdram, *item, x, y, sprite_x - x, sprite_y - y);
            if (sprite == owner.item) {
                owner.item_fraction = fraction;
                owner.item_off_x = sprite_x - x;
                owner.item_off_y = sprite_y - y;
            }
        } else if (hand && !std::isnan(owner.item_fraction)) {
            // By the item's place now, drawn after the hand or before it: a frame behind it, the hand shook around it.
            fraction = owner.item_fraction;
            float x = mem_f32(rdram, owner.item_place);
            float y = mem_f32(rdram, owner.item_place + 4);
            if ((item != nullptr) && (carry_gone(*item, x, y) >= 0.0f)) {
                fraction = moved_fraction(rdram, *item, x, y, owner.item_off_x, owner.item_off_y);
            }
        } else if (hand || (sprite == owner.item)) {
            fraction = panel_fraction(owner, std::fmax(in, carried(rdram, owner)));
        } else {
            fraction = panel_fraction(owner, in);
        }
    }
    // A sprite of a group drawn at a side (a minigame's corner HUD): from that edge of the window, as far in from it as
    // it is from 4:3's.
    int side = (panel < 0) ? side_of(rdram, sprite) : 0;
    if (side != 0) {
        fraction = (side < 0) ? 0.0f : 1.0f;
    }
    // A sprite over the bar: the alignment as far across the window as its x is across the screen, where that x is on
    // the stretched bar. Its x is with its nudge's quarter pixels (recomp_hud_sprite_nudge), which the nudge draws its
    // texels right by as the screen's pixels: the alignment adds their share of the stretch, as it does the whole
    // pixels'. Bobsled Run's racers, placed at their progress's whole pixel and nudged by the part below it, moved
    // the stretch's third of a pixel on each whole pixel and none between, a step every few game frames. One that goes
    // with another (mp_hud_bar_follow), a head on its sled, is aligned by that one's x, so they stay together.
    // A sprite of a group over a split screen's piece (mp_hud_split_group): moved as far as the piece's middle is, its
    // middle's distance from the screen's times how much wider than 4:3 the pieces are drawn (camera_view.c's
    // split_times: the window's, or the picture's widest where that is narrower) less the distance it already has.
    float split_middle = 0.0f;
    bool split = (panel < 0) && (side == 0) && !picture_4x3 && split_of(rdram, sprite, split_middle);
    bool over_bar = (panel < 0) && (side == 0) && !split && (with_bar == OnBar::Over);
    if (over_bar) {
        gpr lead = bar_lead(rdram, sprite);
        float x = bar_sprite_x(rdram, lead);
        auto nudged = nudges.find(lead);
        if (nudged != nudges.end()) {
            x += nudged->second.quarters / 4.0f;
        }
        fraction = std::clamp(x / (float)SCREEN_W, 0.0f, 1.0f);
    }
    sprite_aligned = !picture_4x3 && (over_bar || split || (side != 0) ||
                                      ((panel >= 0) && ((panels[panel].side != 0) || (fraction != 0.5f))));
    if (!sprite_aligned) {
        // Any other sprite in the 4:3 middle (none of a panel's, a side's or the bar's) is drawn where it is, as a
        // message's letter is, and cut off at the window's edges rather than 4:3's: the coins Shell Game's start pours
        // in from the screen's top-left corner, past its left edge, into the player. Only one that reaches past 4:3's
        // edges: one inside them is drawn the same either way. Where it is: from mp_hud_sprite_at, or the x
        // mp_hud_sprite_reach is given (a game whose hook doesn't say how wide has every one reach).
        if (!mp_display_list::picture_is_4x3() && (panel < 0) && (with_bar == OnBar::Off)) {
            if (sprite_boxed) {
                if ((box_left < 0.0f) || (box_right > SCREEN_W)) {
                    reach_start(rdram, gfx);
                }
            } else if (width <= 0.0f) {
                reach_start(rdram, gfx);
            } else if (at) {
                // A sliding group's (mp_hud_slide_group) too, drawn out from its x, as reach_resolve has it for a game
                // that gives the x later.
                sprite_out = slide_out(rdram, sprite, sprite_x, width);
                if (reaches_past_4x3(sprite_x, width) || (sprite_out != 0)) {
                    reach_start(rdram, gfx);
                }
            } else {
                sprite_reach_pending = true;
            }
        }
        return;
    }

    // The alignment a fraction of the window from its left edge (0) to its right (G_EX_ORIGIN_RIGHT): from the panel's
    // edge to the middle (half of it) as it is eased in. A rectangle's x is from there less as much of the screen,
    // which RT64 adds back as it does: from the left edge, the 4:3 middle's left edge, or the right edge less the
    // screen's width. In a picture that stops short of the window's edges, the same fraction of the picture, from the
    // window's centre (where a rectangle's x is from the centre).
    // What a panel owns is aligned to the edge at its side wherever it is (one in the middle to the centre), and the
    // offset takes it the rest of the way: in the frames between the game's own RT64 draws a rectangle, its offset with
    // it, between where it was and where it is, but takes the origin from the newest frame. With the origin following the
    // fraction, a sliding panel was nearly at the next frame's x there and only part of the way to its y, and shook
    // sideways as it slid.
    // RT64 places the origins as far out as the HUD placement has them (hud_share), 16:9's sides by default, so the way
    // between them is that wide, not the window: by the window's, the gathered panels of one wider than 16:9 went past
    // their places and over each other.
    float wide = SCREEN_W + (SCREEN_H * picture_aspect() - SCREEN_W) * hud_share();
    float half = picture_short_half();
    uint16_t origin = (uint16_t)std::lround(G_EX_ORIGIN_RIGHT * fraction);
    int32_t offset = -(int32_t)((origin * SCREEN_W * 4) / G_EX_ORIGIN_RIGHT);
    if (split) {
        float aspect = picture_aspect();
        if ((picture_widest > 4.0f / 3.0f) && (picture_widest < aspect)) {
            aspect = picture_widest;
        }
        float moved = (split_middle - HALF) * (aspect / (4.0f / 3.0f) - 1.0f);
        origin = G_EX_ORIGIN_CENTER;
        offset = (int32_t)std::lround((moved - HALF) * 4.0f);
    } else if ((half > 0.0f) || (panel >= 0)) {
        float from = (half > 0.0f) ? 0.5f : (panels[panel].side + 1) / 2.0f;
        float across = (half > 0.0f) ? half * 2.0f : wide;
        origin = (uint16_t)std::lround(G_EX_ORIGIN_RIGHT * from);
        float out = 0.0f;
        // What is drawn with the panel, not an item or a hand on its way from it, leaves with it: the rest of the way
        // from where the fraction has it to as far out as the window reaches past 4:3.
        if ((panel >= 0) && (fraction == panel_fraction(panels[panel], panels[panel].in))) {
            const float edge = (float)(panels[panel].side * reach_past_4x3());
            out = (edge - (fraction - 0.5f) * (across - SCREEN_W)) * panel_left(rdram, panels[panel]);
        }
        offset = (int32_t)std::lround(((fraction - from) * (across - SCREEN_W) - from * SCREEN_W + out) * 4.0f);
    } else if (over_bar) {
        // The bar under it is stretched over the whole window, past the origins (wide) in one wider than 16:9: the rest
        // of the way out is the offset's. Without it Bobsled Run's flag stood short of the bar's goal there.
        offset += (int32_t)std::lround((fraction - 0.5f) * (SCREEN_H * picture_aspect() - wide) * 4.0f);
    }
    // A rectangle drawn at x is at the origin's fraction of wide plus x plus the offset, so in the screen's pixels, from
    // the 4:3 middle's left edge, that less (wide - SCREEN_W) / 2.
    sprite_shift = wide * origin / G_EX_ORIGIN_RIGHT + offset / 4.0f - (wide - SCREEN_W) / 2.0f;
    GfxCommand commands[8];
    gEXEnable(&commands[0]);
    gEXSetRectAlign(&commands[1], origin, origin, offset, 0, offset, 0);
    scissor_to_window(&commands[3]);
    if ((panel >= 0) && !sprite_clipped) {
        // Drawn whole (see the header). Its alignment is written again where mp_hud_sprite_reach moves it, rather than
        // another after it: a game's display list has little room (sprite_reach_pending).
        reach_far();
        sprite_align = (gpr)(int32_t)MEM_W(0, gfx) + 8;
        sprite_origin = origin;
        sprite_offset = offset;
    }
    // A picture that stops short of the window's edges has its panels cut no further out than the HUD's.
    if (split || over_bar || ((panel >= 0) && (half <= 0.0f))) {
        // A piece's middle, the bar's end, or a panel on its way out, is as far out as the window is wide, and the
        // window's edges a scissor aligns to are the HUD's (scissor_whole_window): in a 32:9 window Face Lift's hands were cut in half at 16:9's,
        // over their faces.
        scissor_whole_window(&commands[6]);
        open_emit(rdram, gfx, commands, 8);
        return;
    }
    whole_screen(&commands[6]);
    open_emit(rdram, gfx, commands, 7);
}

extern "C" float mp_hud_sprite_shift(uint8_t* rdram) {
    return sprite_aligned ? sprite_shift : 0.0f;
}

// Whether mp_hud_sprite_reach may move the sprite being drawn: one reaching past 4:3, drawn as texture rectangles not in
// a box (whose rectangles don't follow its x).
static bool reach_moves(int32_t rects) {
    return sprite_reaching && (rects != 0) && !sprite_boxed;
}

// A sprite whose reach waited on its x (x, in the screen's pixels): it reaches if it reaches past 4:3's edges, or isn't
// drawn as rectangles (turned or flipped: wider than its width, maybe), or it did the last time it was drawn
// (sprite_drawn_past), or it is marked and ever did (sprite_reach_kept), or it is drawn out from its x (slide_out).
// Whether the sprite being drawn reaches.
static bool reach_resolve(uint8_t* rdram, gpr gfx, float x, int32_t rects) {
    if (!sprite_reach_pending) {
        return sprite_reaching;
    }
    sprite_reach_pending = false;
    if (rects != 0) {
        sprite_out = slide_out(rdram, sprite_drawn, x, sprite_reach_width);
    }
    bool past = (rects == 0) || reaches_past_4x3(x, sprite_reach_width) || (sprite_out != 0);
    bool was_past = false;
    bool kept = false;
    if (sprite_drawn != 0) {
        was_past = (sprite_drawn_past.erase(sprite_drawn) != 0);
        if (past) {
            sprite_drawn_past.insert(sprite_drawn);
        }
        if (sprite_unpairing && past && (sprite_reach_kept.size() < REACH_KEPT_MOST)) {
            sprite_reach_kept.insert(sprite_drawn);
        }
        kept = sprite_unpairing && (sprite_reach_kept.count(sprite_drawn) != 0);
    }
    if (!past && !was_past && !kept) {
        return false;
    }
    reach_start(rdram, gfx);
    return true;
}

// A sprite at x about to be moved right by sprite_reach, too far left for that to bring all of it right of the game's
// cut at x 0: moved by its width more, so all of it is whenever any of it is in the window, whether its x is its left
// edge or its middle. The same for every x, so it changes once as the sprite comes in, and never past what a
// rectangle's x holds. In a 4:3 window, where sprite_reach is 0, that is all it is moved by, and one the game doesn't
// cut on the left isn't moved. A panel's is moved with its panel, no further.
static void reach_whole(float x) {
    if (sprite_aligned || !(sprite_reach_width > 0.0f) || (x - sprite_reach_width >= -(float)sprite_reach)) {
        return;
    }
    const int32_t whole = sprite_reach + (int32_t)std::ceil(sprite_reach_width);
    const int32_t most = RECT_MOST - (int32_t)std::ceil(x + sprite_reach_width);
    sprite_reach = std::max(sprite_reach, std::min(whole, most));
}

// The rectangles of a sprite moved right by sprite_reach, drawn as far back left.
static void reach_align(uint8_t* rdram, gpr gfx) {
    // A panel's keeps its origin, its own alignment written again.
    if (sprite_aligned) {
        const int32_t back = sprite_offset - sprite_reach * 4;
        GfxCommand commands[2];
        gEXSetRectAlign(commands, sprite_origin, sprite_origin, back, 0, back, 0);
        for (int i = 0; i < 2; i++) {
            MEM_W(i * 8, sprite_align) = commands[i].values.word0;
            MEM_W(i * 8 + 4, sprite_align) = commands[i].values.word1;
        }
        return;
    }
    // A rectangle drawn at x is at x plus the offset, back by as far as it was moved, with no origin: where the game put
    // it, as a sprite that doesn't reach is drawn. RT64 puts a rectangle aligned to an origin on the grid of the
    // console's pixels from the window's left edge, which 4:3's left edge is off at 16:9 (a third of a pixel at 720p):
    // aligned to the centre, Cake Factory's wall, four sprites side by side, had its outer ones drawn a pixel left of
    // the middle ones, a black line where the first met the second.
    int32_t offset = reach_back();
    GfxCommand commands[3];
    gEXEnable(&commands[0]);
    gEXSetRectAlign(&commands[1], G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, offset, 0, offset, 0);
    open_emit(rdram, gfx, commands, 3);
}

// A boxed picture drawn through a matrix (turned, flipped or scaled: two triangles, which RT64 draws through a
// projection fitted to 4:3 in the window's middle and gEXSetRectAspect doesn't stretch), widened as its rectangles
// would be stretched: its box's edges from the screen's centre as many times as the picture is wider than 4:3, given
// back at its end (mp_hud_sprite_end) with the x the game puts from them. Mario Party's sprite manager draws a boxed
// sprite's quad from its box alone, its x put at the box's left and its scale not used (func_80069394).
static void widen_picture(uint8_t* rdram, gpr x) {
    float half = picture_short_half();
    float wide = (half > 0.0f) ? half * 2.0f : SCREEN_H * picture_aspect();
    float widening = wide / SCREEN_W;
    if (widening <= 1.0f) {
        return;
    }
    gpr sprite = x - SPRITE_X;
    picture_widened = sprite;
    picture_x = MEM_H(SPRITE_X, sprite);
    picture_box_left = MEM_H(SPRITE_BOX_LEFT, sprite);
    picture_box_right = MEM_H(SPRITE_BOX_RIGHT, sprite);
    MEM_H(SPRITE_BOX_LEFT, sprite) = (int16_t)std::lround(HALF + ((float)picture_box_left - HALF) * widening);
    MEM_H(SPRITE_BOX_RIGHT, sprite) = (int16_t)std::lround(HALF + ((float)picture_box_right - HALF) * widening);
}

// A sprite drawn through a matrix (rects 0), at x and y, grouped under its own ID till mp_hud_sprite_end: see the header.
static void turned_start(uint8_t* rdram, gpr gfx, float x, float y, int32_t rects) {
    if ((rects != 0) || (sprite_drawn == 0)) {
        return;
    }
    auto found = turned_sprites.find(sprite_drawn);
    if (found == turned_sprites.end()) {
        found = turned_sprites.emplace(sprite_drawn, Turned{x, y, 0}).first;
    }
    Turned& last = found->second;
    if ((std::fabs(x - last.x) >= TURNED_JUMP) || (std::fabs(y - last.y) >= TURNED_JUMP)) {
        last.generation = (last.generation + 1) % TURNED_GENERATIONS;
    }
    sprite_turned = true;
    turned_sprite = sprite_drawn;
    turned_x = x;
    turned_y = y;
    uint32_t address = (((uint32_t)sprite_drawn & 0x7FFFFF) >> 2) & ((1u << TURNED_ADDRESS_BITS) - 1);
    uint32_t id = TURNED_ID_BASE | (last.generation << TURNED_ADDRESS_BITS) | address;
    GfxCommand commands[3];
    gEXEnable(&commands[0]);
    // Its position always interpolated: a jump has a new ID already, and RT64's own rule for one takes setting off from
    // rest for a jump.
    gEXMatrixGroup(&commands[1], id, G_EX_INTERPOLATE_DECOMPOSE, G_EX_PUSH, TURNED_MODELVIEW,
                   G_EX_COMPONENT_INTERPOLATE, G_EX_COMPONENT_AUTO, G_EX_COMPONENT_AUTO, G_EX_COMPONENT_AUTO,
                   G_EX_COMPONENT_AUTO, G_EX_COMPONENT_SKIP, G_EX_COMPONENT_AUTO, G_EX_ORDER_AUTO, G_EX_EDIT_NONE,
                   G_EX_ASPECT_AUTO, G_EX_COMPONENT_SKIP, G_EX_COMPONENT_AUTO);
    open_emit(rdram, gfx, commands, 3);
}

// The end of a sprite turned_start grouped: its group popped, and where it was drawn kept if it drew anything.
static void turned_end(uint8_t* rdram, gpr gfx) {
    if (!sprite_turned) {
        return;
    }
    sprite_turned = false;
    if (!sprite_empty) {
        Turned& turned = turned_sprites[turned_sprite];
        turned.x = turned_x;
        turned.y = turned_y;
    }
    // The gEXEnable turned_start sent is in the same display list.
    GfxCommand command;
    gEXPopMatrixGroup(&command, TURNED_MODELVIEW);
    close_emit(rdram, gfx, &command, 1);
}

// mp_hud_sprite_reach(gfx, x, rects): the sprite mp_hud_sprite_start began has its x, an s16, at x, and is drawn as
// texture rectangles (rects, not 0) or not.
extern "C" void mp_hud_sprite_reach(uint8_t* rdram, gpr gfx, gpr x, int32_t rects) {
    if (sprite_zoom > 0.0f) {
        return;
    }
    turned_start(rdram, gfx, (float)(int16_t)MEM_H(0, x), (float)(int16_t)MEM_H(SPRITE_Y - SPRITE_X, x), rects);
    if (sprite_picture && sprite_boxed && (rects == 0) && !picture_4x3) {
        widen_picture(rdram, x);
        return;
    }
    if (!reach_resolve(rdram, gfx, (float)(int16_t)MEM_H(0, x), rects) || !reach_moves(rects)) {
        return;
    }
    reach_whole((float)(int16_t)MEM_H(0, x));
    if (sprite_reach == 0) {
        return;
    }
    MEM_H(0, x) = (int16_t)(MEM_H(0, x) + sprite_reach);
    sprite_moved = x;
    sprite_moved_float = false;
    reach_align(rdram, gfx);
}

// mp_hud_sprite_reach_float(gfx, x, rects): mp_hud_sprite_reach for a game whose sprite has its x as a float at x.
extern "C" void mp_hud_sprite_reach_float(uint8_t* rdram, gpr gfx, gpr x, int32_t rects) {
    if (sprite_zoom > 0.0f) {
        return;
    }
    union {
        uint32_t u;
        float f;
    } value;
    value.u = (uint32_t)MEM_W(0, x);
    union {
        uint32_t u;
        float f;
    } y;
    y.u = (uint32_t)MEM_W(FLOAT_SPRITE_Y - FLOAT_SPRITE_X, x);
    turned_start(rdram, gfx, value.f, y.f, rects);
    if (!reach_resolve(rdram, gfx, value.f, rects) || !reach_moves(rects)) {
        return;
    }
    reach_whole(value.f);
    if (sprite_reach == 0) {
        return;
    }
    sprite_moved_word = value.u;
    value.f += (float)sprite_reach;
    MEM_W(0, x) = (int32_t)value.u;
    sprite_moved = x;
    sprite_moved_float = true;
    reach_align(rdram, gfx);
}

// mp_hud_sprite_zoom_fields(at, scale, rects): the sprite mp_hud_sprite_start began, zoomed (with the scene, or by
// recomp_hud_sprite_zoom), has its x and y as floats at at and at + 4 and its scales across and down at scale and
// scale + 4, and is drawn as texture rectangles (rects, not 0) or not. One drawn in triangles has no rectangles for
// zoom_to_sides to zoom at its end: its x and y are moved from the point it is zoomed about as many times as far, and
// its scales made as many times larger, so the game draws it zoomed, and they are put back at its end
// (mp_hud_sprite_end). Log Jam's hills and grass, pictures the screen's width under its zoomed sky, stood at 4:3's
// size, the window black past them. After mp_hud_sprite_reach_float, which leaves a zoomed sprite as it is.
extern "C" void mp_hud_sprite_zoom_fields(uint8_t* rdram, gpr at, gpr scale, int32_t rects) {
    if ((sprite_zoom <= 0.0f) || (rects != 0)) {
        return;
    }
    const gpr places[4] = {at, at + 4, scale, scale + 4};
    // About the line the scene is zoomed about if it is zoomed as much as the scene (zoom_to_sides), else the middle.
    const float centre_y = (std::fabs(sprite_zoom - scene_zoom()) < 0.001f) ? (float)scene_centre / 4.0f : SCREEN_H / 2.0f;
    const float centre[2] = {(float)HALF, centre_y};
    for (int i = 0; i < 4; i++) {
        sprite_fields_kept[i] = (uint32_t)MEM_W(0, places[i]);
        float value = word_float(sprite_fields_kept[i]);
        value = (i < 2) ? (centre[i] + (value - centre[i]) * sprite_zoom) : (value * sprite_zoom);
        MEM_W(0, places[i]) = (int32_t)float_word(value);
    }
    sprite_fields = at;
    sprite_fields_scale = scale;
}

// How far down, in whole pixels, the sprite mp_hud_sprite_start began is to be moved for its top to be in the screen: its
// top at top, height tall, drawn as texture rectangles (rects, not 0) or not. 0 for one not to be moved (see the
// header). By whole pixels, so it lands as far between them as it was.
static int32_t lift_of(float top, float height, int32_t rects) {
    if ((sprite_zoom > 0.0f) || (rects == 0) || sprite_boxed || sprite_picture || sprite_aligned || sprite_bar ||
        sprite_clipped || sprite_turned || !(height > 0.0f) || (height > (float)SCREEN_H)) {
        return 0;
    }
    return ((top < 0.0f) && ((top + height) > 0.0f)) ? (int32_t)std::ceil(-top) : 0;
}

// The rectangles of a sprite moved down by lift drawn as far back up, and as far back left as mp_hud_sprite_reach moved
// them right.
static void lift_align(uint8_t* rdram, gpr gfx, int32_t lift) {
    const bool moved = sprite_reaching && (sprite_moved != 0);
    const int32_t offset = moved ? reach_back() : 0;
    GfxCommand commands[3];
    gEXEnable(&commands[0]);
    gEXSetRectAlign(&commands[1], G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, offset, -lift * 4, offset, -lift * 4);
    open_emit(rdram, gfx, commands, 3);
}

// mp_hud_sprite_lift(gfx, y, above, height, rects): the sprite mp_hud_sprite_start began has its y as an s16 at y, its
// top above that by above, is height tall, and is drawn as texture rectangles (rects, not 0) or not: see the header.
// After mp_hud_sprite_reach, whose x it keeps.
extern "C" void mp_hud_sprite_lift(uint8_t* rdram, gpr gfx, gpr y, float above, float height, int32_t rects) {
    const int16_t value = (int16_t)MEM_H(0, y);
    const int32_t lift = lift_of((float)value - above, height, rects);
    if (lift == 0) {
        return;
    }
    sprite_lifted = y;
    sprite_lifted_float = false;
    sprite_lifted_word = (uint16_t)value;
    MEM_H(0, y) = (int16_t)(value + lift);
    lift_align(rdram, gfx, lift);
}

// mp_hud_sprite_lift_float(gfx, y, height, rects): mp_hud_sprite_lift for a game whose sprite has its y, its centre, as
// a float at y.
extern "C" void mp_hud_sprite_lift_float(uint8_t* rdram, gpr gfx, gpr y, float height, int32_t rects) {
    const uint32_t word = (uint32_t)MEM_W(0, y);
    const int32_t lift = lift_of(word_float(word) - height * 0.5f, height, rects);
    if (lift == 0) {
        return;
    }
    sprite_lifted = y;
    sprite_lifted_float = true;
    sprite_lifted_word = word;
    MEM_W(0, y) = (int32_t)float_word(word_float(word) + (float)lift);
    lift_align(rdram, gfx, lift);
}

// The y of a sprite mp_hud_sprite_lift or mp_hud_sprite_lift_float moved put back, and its rectangles' alignment, but
// for a reaching sprite's, whose end puts that back after.
static void lift_end(uint8_t* rdram, gpr gfx) {
    if (sprite_lifted == 0) {
        return;
    }
    if (sprite_lifted_float) {
        MEM_W(0, sprite_lifted) = (int32_t)sprite_lifted_word;
    } else {
        MEM_H(0, sprite_lifted) = (int16_t)sprite_lifted_word;
    }
    sprite_lifted = 0;
    if (sprite_reaching && (sprite_moved != 0)) {
        return;
    }
    GfxCommand commands[3];
    gEXEnable(&commands[0]);
    gEXSetRectAlign(&commands[1], G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, 0, 0, 0, 0);
    close_emit(rdram, gfx, commands, 3);
}

// Where the game cuts the sprite being drawn, in its x: 0 and 320 but for one reaching past 4:3, REACH_SPARE past the
// play window's left and right edges, in its x as moved (mp_hud_sprite_reach). Whether the game draws a sprite or drops
// it stays in its memory (Mario Party 3's sprite manager fills its frame's buffer and its sprites' places by it), so
// it is by the aspect the game plays by, not the window's (play_reach_past_4x3): in a match a 4:3 window dropped the
// title screen's sprites past 4:3 that its 16:9 and 21:9 peers drew, and the copies differed until they left it.
// Out of one the play aspect is the window's, and so the reach sprite_reach is. One a narrower window draws past its
// edges is drawn there, where the window cuts it.
static int32_t sprite_drop_reach() {
    const int32_t reach = play_reach_past_4x3();
    return (reach > 0) ? std::min(reach + REACH_SPARE, REACH_MOST) : 0;
}

extern "C" float mp_hud_sprite_left(uint8_t* rdram) {
    if (!sprite_reaching) {
        return 0.0f;
    }
    const int32_t moved = (sprite_moved != 0) ? sprite_reach : 0;
    return (float)(moved - sprite_drop_reach());
}

extern "C" float mp_hud_sprite_right(uint8_t* rdram) {
    if (!sprite_reaching) {
        return (float)SCREEN_W;
    }
    const int32_t moved = (sprite_moved != 0) ? sprite_reach : 0;
    return (float)(SCREEN_W + moved + sprite_drop_reach());
}

namespace {
    // How far past 4:3 a picture's edges are carried on each side, in the screen's pixels, as far as a wipe's sides
    // (src/wipe.cpp): a window up to 12 times as wide as it is tall.
    constexpr int32_t FRONT_WIDE = SCREEN_W * 4;
    // The most commands carry_sides looks at.
    constexpr int FRONT_COMMANDS = 8192;
    // gbi.h's gSPTextureRectangle's three commands, and G_SC_NON_INTERLACE, a scissor's mode.
    constexpr uint32_t G_TEXRECT = 0xE4;
    constexpr uint32_t G_RDPHALF_1 = 0xE1;
    constexpr uint32_t G_RDPHALF_2 = 0xF1;
    // The first word of RT64's extended texture rectangle (gEXTextureRectangle, three commands).
    constexpr uint32_t EX_TEXRECT = (RT64_EXTENDED_OPCODE << 24) | G_EX_TEXRECT_V1;
    constexpr uint32_t NON_INTERLACE = 0;
    // The screen's left and right edges in quarter pixels, and the middles of its first and last columns.
    constexpr int32_t QUARTER_W = SCREEN_W * 4;
    constexpr int32_t FIRST_COLUMN = 2;
    constexpr int32_t LAST_COLUMN = QUARTER_W - 2;

    void add(std::vector<Command>& out, const GfxCommand* commands, int count) {
        for (int i = 0; i < count; i++) {
            out.push_back({commands[i].values.word0, commands[i].values.word1});
        }
    }

    // A copy of the texture rectangle at rect (its three commands) a pixel wide at the screen's left edge, its texture
    // coordinates held on the picture's column at x (in quarter pixels), aligned from the screen's centre from
    // ul_offset to lr_offset (quarter pixels).
    void side(std::vector<Command>& out, const Command* rect, int32_t x, int32_t ul_offset, int32_t lr_offset) {
        GfxCommand align[2];
        gEXSetRectAlign(align, G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, ul_offset, 0, lr_offset, 0);
        add(out, align, 2);
        int32_t ulx = (rect[0].w1 >> 12) & 0xFFF;
        int32_t s = (int16_t)(rect[1].w1 >> 16);
        int32_t t = (int16_t)(rect[1].w1 & 0xFFFF);
        int32_t dsdx = (int16_t)(rect[2].w1 >> 16);
        int32_t dtdy = (int16_t)(rect[2].w1 & 0xFFFF);
        // In copy mode a rectangle steps 4 texels a pixel (as the game writes it) for 1: a picture as wide as the
        // screen at a texel a pixel.
        int32_t step = (dsdx == 4 * STEP_ONE) ? STEP_ONE : dsdx;
        // s10.5 from s5.10 a pixel, a quarter pixel at a time.
        int32_t column = s + (x - ulx) * step / 128;
        out.push_back({(G_TEXRECT << 24) | (4u << 12) | (rect[0].w0 & 0xFFF), rect[0].w1 & 0xFF000FFF});
        out.push_back({G_RDPHALF_1 << 24, ((uint32_t)(column & 0xFFFF) << 16) | (uint32_t)(t & 0xFFFF)});
        out.push_back({G_RDPHALF_2 << 24, (uint32_t)(dtdy & 0xFFFF)});
    }

    // The commands from start to *gfx with each texture rectangle as wide as the screen's edges carried to the
    // window's (see the header), after prefix's and before suffix's where there is one. Whether there was.
    bool carry_sides(uint8_t* rdram, gpr gfx, gpr start, const GfxCommand* prefix = nullptr, int prefix_count = 0,
                     const GfxCommand* suffix = nullptr, int suffix_count = 0) {
        gpr end = (int32_t)MEM_W(0, gfx);
        if ((start == 0) || (end <= start) || ((end - start) / 8 > FRONT_COMMANDS)) {
            return false;
        }
        int count = (end - start) / 8;
        std::vector<Command> commands(count);
        for (int i = 0; i < count; i++) {
            commands[i] = {(uint32_t)MEM_W(i * 8, start), (uint32_t)MEM_W(i * 8 + 4, start)};
        }
        std::vector<Command> out;
        add(out, prefix, prefix_count);
        bool carried = false;
        for (int i = 0; i < count; i++) {
            out.push_back(commands[i]);
            if (((commands[i].w0 >> 24) != G_TEXRECT) || (i + 2 >= count) ||
                ((commands[i + 1].w0 >> 24) != G_RDPHALF_1) || ((commands[i + 2].w0 >> 24) != G_RDPHALF_2)) {
                continue;
            }
            out.push_back(commands[i + 1]);
            out.push_back(commands[i + 2]);
            const Command* rect = &commands[i];
            i += 2;
            int32_t lrx = (rect[0].w0 >> 12) & 0xFFF;
            int32_t ulx = (rect[0].w1 >> 12) & 0xFFF;
            if ((ulx != 0) || (lrx < QUARTER_W)) {
                continue;
            }
            carried = true;
            GfxCommand open[4];
            gEXEnable(&open[0]);
            gEXPushScissor(&open[1]);
            gEXSetScissor(&open[2], NON_INTERLACE, G_EX_ORIGIN_CENTER, G_EX_ORIGIN_CENTER, -FRONT_WIDE - HALF, 0,
                          FRONT_WIDE + HALF, SCREEN_H);
            add(out, open, 4);
            // Drawn from 0 to 1, so from the centre less the window's reach to 4:3's left edge. RT64 places that
            // rectangle's right edge from the centre by its offset alone, not its own 1 more: with -HALF - 1 a column
            // of the window's pixels (a game pixel's) was left black at 4:3's left edge.
            side(out, rect, FIRST_COLUMN, -FRONT_WIDE * 4, -4);
            // And from 4:3's right edge to the centre plus the window's reach.
            side(out, rect, LAST_COLUMN, QUARTER_W, (SCREEN_W + FRONT_WIDE - 1) * 4);
            GfxCommand close[3];
            gEXSetRectAlign(&close[0], G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, 0, 0, 0, 0);
            gEXPopScissor(&close[2]);
            add(out, close, 3);
        }
        if (!carried) {
            return false;
        }
        add(out, suffix, suffix_count);
        for (size_t i = 0; i < out.size(); i++) {
            MEM_W((int32_t)(i * 8), start) = (int32_t)out[i].w0;
            MEM_W((int32_t)(i * 8 + 4), start) = (int32_t)out[i].w1;
        }
        MEM_W(0, gfx) = (int32_t)(start + (gpr)(out.size() * 8));
        return true;
    }

    // The most copies of a pattern zoom_to_sides draws beside a rectangle on each side: Mario Party 2's Speed Hockey's
    // 14 pixels of bricks, zoomed 1.16 times, reach a 32:9 window's side in 15.
    constexpr int32_t PATTERN_MOST = 32;

    // A floor's pieces past the picture's sides (recomp_hud_scene_sides) are drawn in lists of the game's patch, not
    // the game's display list, which has room for the game's own: this many lists, one a picture drawn, in turn, so one
    // RT64 hasn't drawn yet isn't written over, each of this many commands. A picture whose pieces don't fit in what is
    // left of one has those past it left out.
    constexpr int32_t FLOOR_LISTS = 4;
    constexpr int32_t FLOOR_COMMANDS = 1024;
    // Past the picture's sides, the floor's squares take their colour from the picture's own in their row this far in
    // from its side at most, where its stage lights don't reach (Toad in the Box's floor, 42 pixels in).
    constexpr int32_t FLOOR_SOURCE = 42;

    // A texture rectangle zoom_to_sides zooms: its corners in quarter pixels of the 4:3 screen, its tile, its texel at
    // its upper left (s10.5), its steps (s5.10), and past, how far its lower right edge takes in beyond lrx and lry (4
    // in copy mode, which takes in the pixel that edge is on).
    struct TextureRect {
        int32_t ulx, uly, lrx, lry, tile, s, t, dsdx, dtdy, past;
    };

    // The texture rectangle whose three commands start at commands[i], as the game's (G_TEXRECT and its two halves) or
    // RT64's extended one placed where it is written (both its origins G_EX_ORIGIN_NONE), as mp_hud_uncut_end draws a
    // rectangle the game cut at the screen's left or top edge: Mario Party 2's Toad Bandstand draws its jungle uncut and
    // zoomed, and its strips at the screen's left edge stayed at 4:3's. Whether there is one there.
    bool texture_rect(const std::vector<Command>& commands, int i, TextureRect& r) {
        if (i + 2 >= (int)commands.size()) {
            return false;
        }
        const Command* rect = &commands[i];
        if (((rect[0].w0 >> 24) == G_TEXRECT) && ((rect[1].w0 >> 24) == G_RDPHALF_1) &&
            ((rect[2].w0 >> 24) == G_RDPHALF_2)) {
            r.lrx = (rect[0].w0 >> 12) & 0xFFF;
            r.lry = rect[0].w0 & 0xFFF;
            r.tile = (rect[0].w1 >> 24) & 0x7;
            r.ulx = (rect[0].w1 >> 12) & 0xFFF;
            r.uly = rect[0].w1 & 0xFFF;
            r.s = (int16_t)(rect[1].w1 >> 16);
            r.t = (int16_t)(rect[1].w1 & 0xFFFF);
            r.dsdx = (int16_t)(rect[2].w1 >> 16);
            r.dtdy = (int16_t)(rect[2].w1 & 0xFFFF);
        } else if ((rect[0].w0 == EX_TEXRECT) &&
                   (((rect[0].w1 >> 3) & 0xFFFFFF) == ((G_EX_ORIGIN_NONE << 12) | G_EX_ORIGIN_NONE))) {
            r.tile = rect[0].w1 & 0x7;
            r.ulx = (int16_t)(rect[1].w0 >> 16);
            r.uly = (int16_t)(rect[1].w0 & 0xFFFF);
            r.lrx = (int16_t)(rect[1].w1 >> 16);
            r.lry = (int16_t)(rect[1].w1 & 0xFFFF);
            r.s = (int16_t)(rect[2].w0 >> 16);
            r.t = (int16_t)(rect[2].w0 & 0xFFFF);
            r.dsdx = (int16_t)(rect[2].w1 >> 16);
            r.dtdy = (int16_t)(rect[2].w1 & 0xFFFF);
        } else {
            return false;
        }
        // In copy mode a rectangle steps 4 texels a pixel (as the game writes it) for 1, and takes in the pixel its
        // lower right edge is on.
        r.past = (r.dsdx == 4 * STEP_ONE) ? 4 : 0;
        return true;
    }

    // A texel in texture coordinates, of 1/4096ths (s's or t's 1/32 times a column's or line's 1/4 times dsdx's or
    // dtdy's 1/1024), rounded down.
    int64_t texel_of(int64_t coord) {
        return (coord >= 0) ? (coord / 4096) : -((-coord + 4095) / 4096);
    }

    // The commands of a picture zoom_to_sides zooms, each tile sized (SetTileSize) past the last row or column the
    // game's texture rectangles drawn from it reach (from t by dtdy to each one's bottom edge, from s by dsdx to its
    // right edge) cut to it, where no other rectangle of the same picture (by its texture image, as one_image reads it)
    // starts inside that edge to go on from it: see the header. A tile that wraps or mirrors on that axis is left as
    // it is, and so is one a rectangle steps backwards on, draws in copy mode or draws from part of a texel.
    // drawn is how wide and tall a sprite is on the screen (0 where that isn't known): by its rectangles' steps, the
    // texels its picture has, and a tile that holds the picture's last row or column is cut there instead, and one of
    // the rows above its last row's strip in no row. The texel the rectangles reach goes on and back by a few as a
    // sprite grows or shrinks, and with it went the tile's size and RT64's texture hash, so RT64 paired none of its
    // strips and drew them a game step at a time.
    void cut_past_edges(std::vector<Command>& commands, const std::vector<TextureRect>& rects,
                        const std::vector<bool>& is_rect, const std::array<float, 2>& drawn) {
        int count = (int)commands.size();
        std::vector<Command> read = commands;
        one_image(read);
        // Each tile's last SetTileSize (its command's index, -1 for none or a LoadTile's), whether it clamps in s and in
        // t (a clamp bit or no mask), the texture image each rectangle's tile was loaded from, and each SetTileSize's
        // tile; for each SetTileSize the last column and row its rectangles reach: INT64_MIN for none drawn yet,
        // INT64_MAX for one that can't be cut.
        int size_at[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
        bool clamps[8][2] = {};
        uint32_t image = 0, loaded = 0;
        std::vector<uint32_t> image_of(count, 0);
        std::vector<int> size_of(count, -1);
        std::unordered_map<int, std::array<int64_t, 2>> reach;
        for (int i = 0; i < count; i++) {
            uint32_t w0 = read[i].w0, w1 = read[i].w1;
            if (is_rect[i]) {
                image_of[i] = loaded;
                size_of[i] = size_at[rects[i].tile];
                i += 2;
                continue;
            }
            switch (w0 >> 24) {
                case 0xF5: {
                    uint32_t tile = (w1 >> 24) & 7;
                    clamps[tile][0] = (((w1 >> 8) & 2) != 0) || (((w1 >> 4) & 0xF) == 0);
                    clamps[tile][1] = (((w1 >> 18) & 2) != 0) || (((w1 >> 14) & 0xF) == 0);
                    break;
                }
                case 0xFD:
                    image = w1;
                    break;
                case 0xF3:
                    loaded = image;
                    break;
                case 0xF4:
                    loaded = image;
                    size_at[(w1 >> 24) & 7] = -1;
                    break;
                case 0xF2:
                    size_at[(w1 >> 24) & 7] = i;
                    reach[i] = {INT64_MIN, INT64_MIN};
                    break;
            }
        }
        for (int i = 0; i < count; i++) {
            if (!is_rect[i] || (size_of[i] < 0)) {
                continue;
            }
            const TextureRect& r = rects[i];
            std::array<int64_t, 2>& last = reach[size_of[i]];
            // Each axis (s across, t down): the rectangle's first and far edge (quarter pixels), its first texel's
            // coordinate (10.5) and its step a pixel (5.10), and the edges of the other axis, which another rectangle
            // going on from this one overlaps. One ending a pixel short of the screen's right edge reaches it zoomed,
            // its texture stepped on into that pixel (zoom_to_sides), so it reaches that pixel's texel too.
            const int64_t first[2] = {r.ulx, r.uly};
            const int64_t edge[2] = {(r.lrx == (SCREEN_W - 1) * 4) ? SCREEN_W * 4 : r.lrx, r.lry};
            const int64_t coord[2] = {r.s, r.t}, step[2] = {r.dsdx, r.dtdy};
            if ((edge[0] <= first[0]) || (edge[1] <= first[1])) {
                continue;
            }
            for (int axis = 0; axis < 2; axis++) {
                if (last[axis] == INT64_MAX) {
                    continue;
                }
                bool met = false;
                for (int j = 0; !met && (j < count); j++) {
                    if (!is_rect[j] || (j == i) || (image_of[j] != image_of[i])) {
                        continue;
                    }
                    const TextureRect& q = rects[j];
                    const int64_t q_first[2] = {q.ulx, q.uly}, q_edge[2] = {q.lrx, q.lry};
                    met = (q_first[axis] > first[axis]) && (q_first[axis] <= edge[axis]) &&
                          (q_first[1 - axis] < edge[1 - axis]) && (q_edge[1 - axis] > first[1 - axis]);
                }
                if (met || !clamps[r.tile][axis] || (step[axis] <= 0) || (r.past != 0)) {
                    last[axis] = INT64_MAX;
                    continue;
                }
                // The texels from the first coordinate to where the far edge reaches, its last the one that edge is
                // in (or the one before, where it falls on a texel's start). A rectangle drawn smaller than its texels
                // (a step of more than a texel a pixel) reaches on the console only the texel its last pixel samples,
                // a pixel short of its far edge.
                int64_t far = coord[axis] * 128 + (edge[axis] - first[axis]) * step[axis];
                if ((step[axis] > 1024) && (edge[axis] - first[axis] > 4)) {
                    far = coord[axis] * 128 + (edge[axis] - first[axis] - 4) * step[axis] + 1;
                }
                int64_t texel = (far > coord[axis] * 128) ? texel_of(far - 1) : texel_of(coord[axis] * 128);
                last[axis] = std::max(last[axis], texel);
            }
        }
        // The picture's columns and rows, by the first rectangle's steps, all of a sprite's the same.
        std::array<int64_t, 2> texels = {0, 0};
        auto first_rect = std::find(is_rect.begin(), is_rect.end(), true);
        if (first_rect != is_rect.end()) {
            const TextureRect& r = rects[first_rect - is_rect.begin()];
            texels = {std::lround(drawn[0] * r.dsdx / 1024.0f), std::lround(drawn[1] * r.dtdy / 1024.0f)};
        }
        // The last row of all its tiles, counted from the picture's first.
        int64_t deepest = 0;
        for (const auto& [at, reached] : reach) {
            deepest = std::max(deepest, (int64_t)((read[at].w1 & 0xFFF) >> 2));
        }
        for (const auto& [at, reached] : reach) {
            uint32_t w0 = commands[at].w0, w1 = commands[at].w1;
            // The tile's first and last texel each way (SetTileSize's uls, ult, lrs and lrt, 10.2), and where each
            // last one is in its word.
            const int64_t tile_first[2] = {((w0 >> 12) & 0xFFF) >> 2, (w0 & 0xFFF) >> 2};
            const int64_t tile_last[2] = {((w1 >> 12) & 0xFFF) >> 2, (w1 & 0xFFF) >> 2};
            // How far into the picture the tile's texels start counting: a strip loaded from row 0 of an image of its
            // own (one_image) counts from that strip's first row.
            const int64_t ahead[2] = {0, (int64_t)((read[at].w0 & 0xFFF) >> 2) - tile_first[1]};
            const int shift[2] = {12, 0};
            std::array<int64_t, 2> last = reached;
            for (int axis = 0; axis < 2; axis++) {
                // The picture's last texel, where this tile holds it and the rectangles reach no further (a texel for
                // their edges' rounding): a sprite drawn at another size than its game's hook says is cut by its reach.
                const int64_t own = texels[axis] - 1 - ahead[axis];
                if ((last[axis] != INT64_MIN) && (last[axis] != INT64_MAX) && (texels[axis] > 0) &&
                    (own >= tile_first[axis]) && (own <= tile_last[axis]) && (last[axis] <= own + 1)) {
                    last[axis] = own;
                }
                // A strip above the picture's last one holds rows of the picture down to its own last, and is left
                // whole. One loaded by a LoadBlock from an image of its own isn't met by the next above (image_of), and
                // cut by its reach it changed size with the sprite's scale as the last one did.
                if ((axis == 1) && (own > tile_last[1]) && (texels[1] - 1 <= deepest)) {
                    continue;
                }
                if ((last[axis] == INT64_MIN) || (last[axis] == INT64_MAX) || (last[axis] >= tile_last[axis]) ||
                    (last[axis] < tile_first[axis]) || (((w1 >> shift[axis]) & 3) != 0)) {
                    continue;
                }
                w1 = (w1 & ~(0xFFFu << shift[axis])) | ((uint32_t)(last[axis] << 2) << shift[axis]);
            }
            commands[at].w1 = w1;
        }
    }

    // A place on the screen in quarter pixels, from centre (a quarter pixel's), zoomed about it by zoom.
    int32_t zoomed(int32_t at, int32_t centre, float zoom) {
        return (int32_t)std::lround(centre + (at - centre) * zoom);
    }

    // The texel (s10.5) a texture rectangle zoomed by zoom about centre (quarter pixels) starts at, across (s): the
    // game's rectangle from edge (quarter pixels) at texel, step a pixel (s5.10), zoomed from near to far, which RT64
    // steps new_step a pixel. RT64 draws it from its own quarter-pixel edges, as all three games have it built
    // (RT64_SUBPIXEL_TEXRECTS), its texel at the first one, and the one at the last as many whole thirty-seconds of a
    // texel on as its steps make, rounded down; one in copy mode from the whole pixel its left edge is in to the end of
    // the one its right edge is in. Taken here to start on the next whole pixel, as RT64 draws one without that, a
    // rectangle's picture was up to three quarters of a pixel left of its place, by as much as its edge was past a
    // whole one, so pictures that scroll together shook against each other: the distances on Mario Party 3's
    // Ridiculous Relay's signs and pipes, digits drawn over the scrolled strip the sign is in
    // (n64hub/mario-party-trinity-recomp#372).
    // The zoomed texture is drawn at 4:3's place or ahead of it, at both ends and so all along, never behind. A step can
    // only be whole 1024ths of a texel, and one 1.125 times smaller is off by up to a 2048th a pixel, a sixth of a texel
    // across the screen's width. Begun where the game's is, a rectangle's texels fell further and further behind along
    // it, and where a picture over it ends, the texel it hides at 4:3 showed in the window's pixel past that edge. Mario
    // Party 2's Archer-ival draws its brick wall over a backdrop of sky, which the wall hides to its last pixel at 4:3:
    // zoomed 1.125 times in a window 4096 by 2160, a pixel-wide line of the sky stood the wall's height down its right
    // edge (n64hub/mario-party-2-recomp#367). Ahead by less than a window's pixel, the pixel left of a picture's edge
    // still shows the texel there at 4:3. Not down (t): a picture the game draws in bands of rows, each a rectangle of
    // its own, would show a band's next row a window row early, as a line across where the bands meet (Archer-ival's
    // counter, tried); down, rectangles start at the place their top is zoomed from.
    int32_t zoomed_texel(int32_t edge, int32_t texel, int32_t step, int32_t near, int32_t far, int32_t new_step,
                         int32_t centre, float zoom, bool copy) {
        // Where RT64 draws the game's rectangle from at 4:3, and the zoomed one from and to.
        int32_t first = copy ? (edge & ~3) : edge;
        int32_t start = copy ? (near & ~3) : near, end = copy ? ((far | 3) + 1) : far;
        // The game's texel at a place at 4:3, thirty-seconds of a texel, and the place one zoomed is zoomed from.
        auto game = [&](double a) { return texel + (a - first) * step / 128.0; };
        auto from = [&](int32_t a) { return centre + (a - centre) / (double)zoom; };
        int32_t across = (int32_t)(((int64_t)new_step * (end - start)) >> 7);
        // Ahead: on in the texture from the game's, as far as it steps (behind, for a texture run backwards).
        double at_start = game(from(start));
        double at_end = game(from(end)) - across;
        constexpr double ROUNDING = 1.0 / 4096.0;
        if (step >= 0) {
            return (int32_t)std::ceil(std::max(at_start, at_end) - ROUNDING);
        }
        return (int32_t)std::floor(std::min(at_start, at_end) + ROUNDING);
    }

    // The pieces of a floor (recomp_hud_scene_sides) past the sides of a picture zoomed by zoom about the line centre_y
    // (quarter pixels), half quarter pixels either side of the window's centre, in the rows of its rectangle r, those
    // it draws: in each row, the squares the floor's table puts past the screen's sides, each a texture rectangle a row
    // tall of one texel stretched, the colour of its square's in that row in from the side, every other one the
    // other's. The table has a row for each of the screen's from floor_top down, four ints a row in sixteenths of a
    // pixel: where the square the row's first pixel is in ends and how wide the squares there are, and where the one
    // its last pixel is in starts and how wide those are. A floor in perspective, its squares are as wide all along a
    // row, so they go on so past the sides, and a pattern's copies drew a row's squares as wide as the pattern, a
    // sawtooth (Toad in the Box's floor, #354). Each source texel is one of the rectangle's own, the only ones loaded
    // as it is drawn, and its pieces are drawn after it, in the floor's list for this picture (list, 0 for none yet,
    // used commands of it so far), called from out.
    void floor_pieces(uint8_t* rdram, std::vector<Command>& out, const TextureRect& r, float zoom, int32_t centre_y,
                      float half, int32_t floor_top, gpr& list, int32_t& used) {
        // The window's sides, unzoomed, and a pixel past them.
        float far_left = HALF * 4 - half / zoom - 4, far_right = HALF * 4 + half / zoom + 4;
        // The pixel a square's edge at at starts on: a pixel is in a square where its middle is.
        auto edge = [](float at) { return (int32_t)std::ceil(at - 0.5f); };
        std::vector<Command> pieces;
        int32_t first = std::max(floor_top, (r.uly + 3) / 4), last = std::min(SCREEN_H, r.lry / 4);
        for (int32_t y = first; y < last; y++) {
            int32_t top = zoomed(y * 4, centre_y, zoom);
            if (top >= SCREEN_H * 4) {
                break;
            }
            int32_t bottom = zoomed(y * 4 + 4, centre_y, zoom);
            gpr row = scene_floor_rows + (gpr)((y - floor_top) * 16);
            float left_end = (int32_t)MEM_W(0, row) / 16.0f, left_width = (int32_t)MEM_W(4, row) / 16.0f,
                  right_start = (int32_t)MEM_W(8, row) / 16.0f, right_width = (int32_t)MEM_W(12, row) / 16.0f;
            if (!(left_width >= 1.0f) || !(right_width >= 1.0f)) {
                continue;
            }
            // Its rows stepped as the rectangle's own, zoomed, from the texel at its zoomed top. Held to one texel down
            // too, the floor's rows past the sides were a row off the picture's every eighth row in a window of 1.9
            // (zoomed 1.125 times), with a line of black between the first and the copies above it.
            float from_y = centre_y + (top - centre_y) / zoom;
            int32_t t = (int32_t)std::lround(r.t + (from_y - r.uly) * r.dtdy / 128.0f);
            int32_t dtdy = (int32_t)std::lround(r.dtdy / zoom);
            auto piece = [&](int32_t x0, int32_t x1, int32_t source) {
                if ((x0 >= x1) || (source * 4 < r.ulx) || (source * 4 + 4 > r.lrx)) {
                    return;
                }
                int32_t left = zoomed(x0 * 4, HALF * 4, zoom), right = zoomed(x1 * 4, HALF * 4, zoom);
                if (left >= right) {
                    return;
                }
                int32_t s = (int32_t)std::lround(r.s + ((source * 4 + 2) - r.ulx) * r.dsdx / 128.0f);
                GfxCommand rect[3];
                gEXTextureRectangle(rect, G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, left, top, right, bottom, r.tile, s, t,
                                    0, dtdy);
                add(pieces, rect, 3);
            };
            // Right: the square the last pixel is in, its colour from its middle, and the one before it, from its
            // middle no further in than FLOOR_SOURCE.
            int32_t start = edge(right_start);
            if (start < SCREEN_W) {
                int32_t low = std::max(edge(right_start - right_width), SCREEN_W - FLOOR_SOURCE);
                int32_t sources[2] = {(start + SCREEN_W - 1) / 2, (low <= start - 1) ? (low + start - 1) / 2 : -1};
                for (int32_t k = 0; k < PATTERN_MOST; k++) {
                    int32_t x0 = std::max(edge(right_start + k * right_width), SCREEN_W);
                    if (x0 * 4 >= far_right) {
                        break;
                    }
                    piece(x0, edge(right_start + (k + 1) * right_width), sources[k % 2]);
                }
            }
            // Left, likewise.
            int32_t end = edge(left_end);
            if (end > 0) {
                int32_t high = std::min(edge(left_end + left_width), FLOOR_SOURCE) - 1;
                int32_t sources[2] = {(end - 1) / 2, (high >= end) ? (end + high) / 2 : -1};
                for (int32_t k = 0; k < PATTERN_MOST; k++) {
                    int32_t x1 = std::min(edge(left_end - k * left_width), 0);
                    if (x1 * 4 <= far_left) {
                        break;
                    }
                    piece(edge(left_end - (k + 1) * left_width), x1, sources[k % 2]);
                }
            }
        }
        if (pieces.empty()) {
            return;
        }
        if (list == 0) {
            scene_floor_list = (scene_floor_list + 1) % FLOOR_LISTS;
            list = scene_floor_lists + (gpr)(scene_floor_list * FLOOR_COMMANDS * 8);
            used = 0;
        }
        if (used + (int32_t)pieces.size() + 1 > FLOOR_COMMANDS) {
            return;
        }
        gpr at = list + (gpr)(used * 8);
        for (size_t i = 0; i < pieces.size(); i++) {
            MEM_W((int32_t)(i * 8), at) = (int32_t)pieces[i].w0;
            MEM_W((int32_t)(i * 8 + 4), at) = (int32_t)pieces[i].w1;
        }
        MEM_W((int32_t)(pieces.size() * 8), at) = (int32_t)0xDF000000;
        MEM_W((int32_t)(pieces.size() * 8 + 4), at) = 0;
        used += (int32_t)pieces.size() + 1;
        out.push_back({0xDE000000u, (uint32_t)at});
    }

    // A scene's patch (recomp_hud_scene_patches), as the game's patch lays it out, eight floats: the rows its picture has
    // (0 for any picture), within two; the piece's left, top, width and height in the picture, in pixels of the 4:3
    // screen, or of the picture's own where its hook says where it is (mp_hud_patches_picture); where the piece's upper
    // left is drawn again; and how far across the next copy of it is from there (left where it is below 0), as many
    // times as reach the window's side, 0 for once. Fractions of a pixel are drawn to the quarter: a row of a floor in
    // perspective repeats at no whole number.
    struct ScenePatch {
        float rows, x, y, w, h, to_x, to_y, step;
    };
    // The lists of the game's patch they are drawn in, one a picture with any, in turn, so one RT64 hasn't drawn yet
    // isn't written over; and the most copies of one patch, a strip 8 pixels wide out to a 32:9 window's side.
    constexpr int32_t PATCH_LISTS = 8;
    constexpr int32_t PATCH_MOST = 40;

    // The scene's patches for the picture about to be drawn, its rectangles spanning rows rows of the 4:3 screen.
    std::vector<ScenePatch> picture_patches(uint8_t* rdram, float rows) {
        std::vector<ScenePatch> patches;
        for (int32_t i = 0; i < scene_patch_count; i++) {
            ScenePatch patch;
            gpr at = scene_patches + (gpr)(i * (int32_t)sizeof(ScenePatch));
            patch.rows = mem_f32(rdram, at);
            patch.x = mem_f32(rdram, at + 4);
            patch.y = mem_f32(rdram, at + 8);
            patch.w = mem_f32(rdram, at + 12);
            patch.h = mem_f32(rdram, at + 16);
            patch.to_x = mem_f32(rdram, at + 20);
            patch.to_y = mem_f32(rdram, at + 24);
            patch.step = mem_f32(rdram, at + 28);
            if ((patch.rows <= 0.0f) || (std::fabs(patch.rows - rows) <= 2.0f)) {
                patches.push_back(patch);
            }
        }
        return patches;
    }

    // A scene's soft patch (recomp_hud_scene_soft_patches), as the game's patch lays it out, eight 16-bit numbers: the
    // piece's left, top, width and height in its picture's own pixels, where its upper left is drawn again and how far
    // across the next copy of it is from there, as a ScenePatch's; and over how many pixels it fades in from its edges,
    // 0 for none, below 0 for an ellipse in place of the whole rectangle.
    struct SoftPatch {
        int32_t x, y, w, h, to_x, to_y, step, soft;
    };

    // The scene's soft patches for a picture of this many rows.
    std::vector<SoftPatch> picture_soft_patches(uint8_t* rdram, float rows) {
        std::vector<SoftPatch> patches;
        if (std::fabs(scene_soft_rows - rows) > 2.0f) {
            return patches;
        }
        for (int32_t i = 0; i < scene_soft_count; i++) {
            gpr at = scene_soft + (gpr)(i * 16);
            patches.push_back({MEM_H(0, at), MEM_H(2, at), MEM_H(4, at), MEM_H(6, at), MEM_H(8, at), MEM_H(10, at),
                               MEM_H(12, at), MEM_H(14, at)});
        }
        return patches;
    }

    // A picture of this many patches or more has its sides composed (compose_sides), in the last list's memory; one of
    // fewer is drawn patch by patch, such as Hot Bob-omb's row of Bob-ombs, six patches of a picture that moves.
    constexpr int32_t SIDES_LEAST = 64;
    // How many of the lists are drawn in.
    int32_t patch_lists_drawn() {
        return ((scene_patch_count >= SIDES_LEAST) || (scene_soft_count > 0)) ? PATCH_LISTS - 1 : PATCH_LISTS;
    }

    // Draws pieces in a picture's list of the scene's patches (list, 0 for none yet, used commands of it so far),
    // called from out: not where they don't fit in what is left of it, which stderr says once a table, as the window's
    // sides are then black in places.
    void patch_pieces(uint8_t* rdram, std::vector<Command>& out, const std::vector<Command>& pieces, gpr& list,
                      int32_t& used) {
        if (pieces.empty()) {
            return;
        }
        if (list == 0) {
            scene_patch_list = (scene_patch_list + 1) % patch_lists_drawn();
            list = scene_patch_lists + (gpr)(scene_patch_list * scene_patch_commands * 8);
            used = 0;
        }
        if (used + (int32_t)pieces.size() + 1 > scene_patch_commands) {
            static gpr said = 0;
            if (said != scene_patches) {
                said = scene_patches;
                fprintf(stderr, "[hud] a scene's patches (the table at 0x%08X) need more than their %d commands a list\n",
                        (uint32_t)scene_patches, scene_patch_commands);
            }
            return;
        }
        gpr at = list + (gpr)(used * 8);
        for (size_t i = 0; i < pieces.size(); i++) {
            MEM_W((int32_t)(i * 8), at) = (int32_t)pieces[i].w0;
            MEM_W((int32_t)(i * 8 + 4), at) = (int32_t)pieces[i].w1;
        }
        MEM_W((int32_t)(pieces.size() * 8), at) = (int32_t)0xDF000000;
        MEM_W((int32_t)(pieces.size() * 8 + 4), at) = 0;
        used += (int32_t)pieces.size() + 1;
        out.push_back({0xDE000000u, (uint32_t)at});
    }

    // A piece of a rectangle, length quarter pixels long from texel first on by step, kept to the texels the rectangle
    // itself draws, from rect_first on over rect_texels (texels in 32nds, steps in 1024ths a pixel). A piece whose edge
    // is a little past the rectangle's (draw_patches) would take in a texel its tile doesn't hold, a light line beside it.
    void keep_texels(int32_t& first, int32_t& step, int32_t length, int32_t rect_first, float rect_texels) {
        if ((step <= 0) || (length <= 0)) {
            return;
        }
        float last = first + length * step / 128.0f, rect_last = rect_first + rect_texels;
        if ((first >= rect_first) && (last <= rect_last + 1.0f)) {
            return;
        }
        float from = std::max((float)first, (float)rect_first), to = std::min(last, rect_last);
        if (to > from) {
            first = (int32_t)std::lround(from);
            step = std::max(1, (int32_t)((to - from) * 128.0f / length));
        }
    }

    // The parts of patches (picture_patches) that are in the rectangle r, each drawn where its patch says, zoomed with
    // the picture (by zoom about centre_y), out to half quarter pixels from the screen's middle, the window's side.
    // Drawn right after r, whose texels are the only ones loaded then, in the picture's list (list, 0 for none yet, used
    // commands of it so far), called from out: what the scene draws after the picture is drawn over them as over it.
    // A part that lands on the picture itself on rows under r's would be drawn over by the rectangles of those rows:
    // it is drawn only where late is set, by a second call once the whole picture is drawn and r's texels are loaded
    // again, and the others only where it isn't. Whether any part was left for the other call.
    bool draw_patches(uint8_t* rdram, std::vector<Command>& out, const std::vector<ScenePatch>& patches,
                      const TextureRect& r, float zoom, int32_t centre_y, float half, gpr& list, int32_t& used,
                      bool late = false) {
        bool left_out = false;
        const bool copy = (r.past != 0);
        const int32_t step_s = copy ? STEP_ONE : r.dsdx;
        const int32_t new_dsdx = (int32_t)std::lround(r.dsdx / zoom);
        const int32_t new_dtdy = (int32_t)std::lround(r.dtdy / zoom);
        const float middle = HALF * 4;
        const float scale = patched_scale * 4.0f;
        auto across = [&](float x) { return (int32_t)std::lround(middle + (x - middle) * zoom); };
        auto down = [&](float y) { return (int32_t)std::lround(centre_y + (y - centre_y) * zoom); };
        std::vector<Command> pieces;
        for (const ScenePatch& patch : patches) {
            // The patch's part in the rectangle, in quarter pixels of the 4:3 screen. Of a picture at a place of its own,
            // whose rectangles' edges the game cut to the quarter pixel, an edge of the patch's as near one is kept as it
            // is: two patches side by side from rows or columns cut differently have to meet, not stand a quarter apart.
            float patch_x = patched_x * 4.0f + patch.x * scale, patch_y = patched_y * 4.0f + patch.y * scale;
            const float near = (patched_rows > 0.0f) ? 2.0f : 0.0f;
            auto edge = [&](float mine, float rect, bool least) {
                return (std::fabs(mine - rect) < near) ? mine : (least ? std::min(mine, rect) : std::max(mine, rect));
            };
            float from_x = edge(patch_x, (float)r.ulx, false), to_x = edge(patch_x + patch.w * scale, (float)(r.lrx + r.past), true);
            float from_y = edge(patch_y, (float)r.uly, false), to_y = edge(patch_y + patch.h * scale, (float)(r.lry + r.past), true);
            if ((from_x >= to_x) || (from_y >= to_y)) {
                continue;
            }
            float dy = (patch.to_y - patch.y) * scale;
            int32_t top = down(from_y + dy), bottom = std::min(down(to_y + dy), SCREEN_H * 4);
            if ((top >= bottom) || (bottom <= 0)) {
                continue;
            }
            int32_t t = (int32_t)std::lround(r.t + (centre_y + (top - centre_y) / zoom - dy - r.uly) * r.dtdy / 128.0f);
            bool under = (bottom > down(r.lry + r.past));
            for (int32_t k = 0; k < PATCH_MOST; k++) {
                float dx = (patch.to_x - patch.x + k * patch.step) * scale;
                int32_t left = across(from_x + dx), right = across(to_x + dx);
                if ((under && (right > across(0)) && (left < across(SCREEN_W * 4))) != late) {
                    left_out = true;
                    if (patch.step == 0.0f) {
                        break;
                    }
                    continue;
                }
                // Past the window's side it goes toward, none after it is in the window; short of the other, one may be.
                if (((patch.step <= 0.0f) && (right <= middle - half)) || ((patch.step >= 0.0f) && (left >= middle + half))) {
                    break;
                }
                if ((right > middle - half) && (left < middle + half) && (left < right)) {
                    float at = middle + (left - middle) / zoom - dx;
                    int32_t s = (int32_t)std::lround(r.s + (at - r.ulx) * step_s / 128.0f);
                    int32_t piece_s = s, piece_t = t, piece_dsdx = new_dsdx, piece_dtdy = new_dtdy;
                    if ((near > 0.0f) && !copy) {
                        keep_texels(piece_s, piece_dsdx, right - left, r.s, (r.lrx - r.ulx) * r.dsdx / 128.0f);
                        keep_texels(piece_t, piece_dtdy, bottom - top, r.t, (r.lry - r.uly) * r.dtdy / 128.0f);
                    }
                    GfxCommand rect[3];
                    gEXTextureRectangle(rect, G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, left, top, right - r.past,
                                        bottom - r.past, r.tile, piece_s, piece_t, piece_dsdx, piece_dtdy);
                    add(pieces, rect, 3);
                }
                if (patch.step == 0.0f) {
                    break;
                }
            }
        }
        patch_pieces(rdram, out, pieces, list, used);
        return left_out;
    }

    // The sides of a picture with patches, each composed once as a picture of its own and drawn in strips as the game
    // draws its own, in place of a rectangle for each patch (draw_patches). Mario Party 2's Grab Bag goes on past its
    // sides by 487 small blocks, up to 1,900 rectangles a frame in a 32:9 window, and RT64, which compares a frame's
    // rectangles with those of the frame before to draw the frames between, took a second a frame as its camera closed
    // in and every one of them moved. Composed, they are about 80, as many in any window.
    //
    // Sides of a picture (compose_sides), in its own pixels, 0 to 320 across the 4:3 screen and its rows down from its
    // first: what was read of it, and the two sides made from it, in the picture's own format (RGBA16, or colour indices
    // as CI8, drawn by the picture's own palette), kept while its texels they are made from stay as they were.
    struct Sides {
        float rows = 0.0f;
        // How many bytes a texel of the picture is, and one of its sides: those painted from soft patches, whose mixed
        // colours a picture of colour indices has none for, are RGBA16.
        int32_t bytes = 0, side_bytes = 0;
        // The picture's texels, whether each has been read, and whether the sides are made from it.
        std::vector<uint16_t> texels;
        std::vector<uint8_t> read, used;
        // The 256 colours (RGBA16) its indices are of, for soft patches (paint_soft).
        std::vector<uint16_t> palette;
        // Each of the picture's rectangles' first row and the one past its last.
        std::vector<std::array<int32_t, 2>> strips;
        // Whether the sides were tried to be made of those texels, and whether they were; where in the game's memory they
        // are, and how many bytes were kept for them there.
        bool tried = false, made = false;
        gpr at = 0;
        int32_t kept = 0;
        // Whether of two patches over one another the first shows (at_one_depth).
        bool first_shows = false;
        // The left and the right side: where each starts, in the picture's pixels, how wide and tall it is, where it is
        // in the game's memory, and its bytes as they are there. Each has a column and a row over, for the filter.
        struct Side {
            int32_t x = 0, y = 0, width = 0, height = 0;
            gpr at = 0;
            std::vector<uint8_t> data;
        };
        std::array<Side, 2> side;
    };
    // A scene's pictures with sides, the tables they were made from (the patches' and the soft ones'), and how many
    // bytes they take at the end of the lists' memory.
    std::vector<Sides> scene_sides;
    int32_t scene_sides_bytes = 0;
    std::pair<gpr, gpr> scene_sides_tables = {0, 0};
    // How far past the 4:3 screen's sides they go, in the picture's pixels: a 32:9 window's side and some over.
    constexpr int32_t SIDES_PAST = 272;
    constexpr int32_t SIDES_WIDE = SCREEN_W + 2 * SIDES_PAST;

    // Where the texels of each of a picture's rectangles are in the game's memory: of the tile it draws, its first
    // texel, and the bytes from one of its rows to the next. CI4, two texels a byte, is read as the CI8 that draws the
    // same by its tile's 16 colours (palette, the first of them). A texel is 0 bytes for one this can't read: of another
    // format than those and RGBA16, or not loaded from an image in the commands before it.
    struct StripTexels {
        gpr at = 0;
        int32_t bytes = 0, stride = 0, rows = 0, columns = 0, first_s = 0, first_t = 0;
        bool half = false;
        uint16_t palette = 0;

        uint16_t texel(uint8_t* rdram, int32_t s, int32_t t) const {
            gpr row = at + (gpr)(t * stride);
            if (half) {
                return (uint16_t)(palette | ((MEM_BU(0, row + (gpr)(s / 2)) >> (((s & 1) == 0) ? 4 : 0)) & 0xF));
            }
            return (bytes == 2) ? (uint16_t)MEM_HU(0, row + (gpr)(s * 2)) : (uint16_t)MEM_BU(0, row + (gpr)s);
        }
    };

    std::vector<StripTexels> strip_texels(const std::vector<Command>& commands, const std::vector<TextureRect>& rects,
                                          const std::vector<bool>& is_rect) {
        int count = (int)commands.size();
        std::vector<StripTexels> found(count);
        Command image{}, load{}, load_tile{}, tiles[8]{}, sizes[8]{}, loaded_image{};
        uint32_t segments[16]{};
        for (int i = 0; i < count; i++) {
            const Command& c = commands[i];
            if (!is_rect[i]) {
                switch (c.w0 >> 24) {
                    case 0xFD: image = c; break;
                    case 0xF5: tiles[(c.w1 >> 24) & 7] = c; break;
                    case 0xF2: sizes[(c.w1 >> 24) & 7] = c; break;
                    case 0xF3:
                    case 0xF4:
                        load = c;
                        load_tile = tiles[(c.w1 >> 24) & 7];
                        loaded_image = image;
                        break;
                    // A segment's address (G_MOVEWORD of G_MW_SEGMENT).
                    case 0xDB:
                        if (((c.w0 >> 16) & 0xFF) == 0x06) {
                            segments[((c.w0 & 0xFFFF) / 4) & 0xF] = c.w1;
                        }
                        break;
                }
                continue;
            }
            const Command& tile = tiles[rects[i].tile];
            const Command& size = sizes[rects[i].tile];
            int at = i;
            i += 2;
            uint32_t format = (tile.w0 >> 19) & 0x1F, image_size = (loaded_image.w0 >> 19) & 3;
            gpr address = image_address(loaded_image.w1, segments);
            // Loaded at the start of the same TMEM the tile draws from, its texels not shifted.
            if ((address == 0) || (load.w0 == 0) || (tile.w0 == 0) || (size.w0 == 0) || (image_size == 0) ||
                ((tile.w0 & 0x1FF) != (load_tile.w0 & 0x1FF)) || ((tile.w1 & 0x3C0F) != 0) ||
                ((format != 0x02) && (format != 0x08) && (format != 0x09))) {
                continue;
            }
            StripTexels& strip = found[at];
            int32_t texel = (format == 0x02) ? 2 : 1, image_texel = 1 << (image_size - 1);
            int32_t image_row = (int32_t)((loaded_image.w0 & 0xFFF) + 1) * image_texel;
            int32_t uls = (load.w0 >> 12) & 0xFFF, ult = load.w0 & 0xFFF, lrs = (load.w1 >> 12) & 0xFFF;
            int32_t line = row_bytes(tile);
            int32_t start;
            if ((load.w0 >> 24) == 0xF4) {
                start = (ult / 4) * image_row + (uls / 4) * image_texel;
                strip.stride = image_row;
                strip.rows = (int32_t)((load.w1 & 0xFFF) - ult) / 4 + 1;
                strip.columns = ((lrs - uls) / 4 + 1) * image_texel / texel;
            } else {
                start = ult * image_row + uls * image_texel;
                strip.stride = line;
                strip.rows = (line > 0) ? (lrs - uls + 1) * image_texel / line : 0;
                strip.columns = line / texel;
            }
            strip.half = (format == 0x08);
            if (strip.half) {
                strip.columns *= 2;
                strip.palette = (uint16_t)(((tile.w1 >> 20) & 0xF) << 4);
            }
            strip.at = address + (gpr)start;
            strip.first_s = ((size.w0 >> 12) & 0xFFF) / 4;
            strip.first_t = (size.w0 & 0xFFF) / 4;
            strip.bytes = texel;
        }
        return found;
    }

    // Whether a picture is drawn against the depth buffer, all of it at one depth (Mario Party 2's Balloon Burst), so of
    // two pieces over one another the one drawn first shows: by the last render mode set before its first rectangle,
    // in its own commands, before them in the game's list (start), or in a list either calls. Nothing where none of them
    // says.
    std::optional<bool> at_one_depth(uint8_t* rdram, gpr start, const std::vector<Command>& commands,
                                     const std::vector<bool>& is_rect) {
        constexpr int32_t BEFORE = 256, CALLED = 64;
        constexpr uint32_t Z_CMP = 0x10;
        // Whether c sets the render mode, and then whether that compares depths.
        auto sets = [](const Command& c, bool& depth) {
            if ((c.w0 == 0xE200001Cu) || ((c.w0 >> 24) == 0xEF)) {
                depth = (c.w1 & Z_CMP) != 0;
                return true;
            }
            return false;
        };
        int32_t i = 0;
        while ((i < (int32_t)commands.size()) && !is_rect[i]) {
            i++;
        }
        while (--i >= -BEFORE) {
            Command c = (i >= 0) ? commands[i] : Command{(uint32_t)MEM_W(i * 8, start), (uint32_t)MEM_W(i * 8 + 4, start)};
            bool depth = false;
            if (sets(c, depth)) {
                return depth;
            }
            // The end of a list before this one.
            if ((c.w0 >> 24) == 0xDF) {
                return std::nullopt;
            }
            if ((c.w0 == 0xDE000000u) && ((c.w1 >> 23) == (0x80000000u >> 23))) {
                bool found = false;
                for (int32_t k = 0; k < CALLED; k++) {
                    gpr at = (gpr)(int32_t)c.w1 + (gpr)(k * 8);
                    Command called{(uint32_t)MEM_W(0, at), (uint32_t)MEM_W(4, at)};
                    if ((called.w0 >> 24) == 0xDF) {
                        break;
                    }
                    found = sets(called, depth) || found;
                }
                if (found) {
                    return depth;
                }
            }
        }
        return std::nullopt;
    }

    // Where a picture's commands load its palette before its first rectangle: from the one that sets the image to the
    // LoadTLUT of all 256 colours, or none.
    std::optional<std::array<int, 2>> palette_load(const std::vector<Command>& commands, const std::vector<bool>& is_rect) {
        std::optional<std::array<int, 2>> load;
        int image = -1;
        for (int i = 0; (i < (int)commands.size()) && !is_rect[i]; i++) {
            const Command& c = commands[i];
            if ((c.w0 >> 24) == 0xFD) {
                image = i;
            } else if ((image >= 0) && ((c.w0 >> 24) == 0xF0) && (((c.w1 >> 14) & 0x3FF) == 255)) {
                load = {image, i};
            }
        }
        return load;
    }

    // That palette's colours, or none.
    std::vector<uint16_t> picture_palette(uint8_t* rdram, const std::vector<Command>& commands,
                                          const std::vector<bool>& is_rect) {
        std::vector<uint16_t> palette;
        const std::optional<std::array<int, 2>> load = palette_load(commands, is_rect);
        if (!load) {
            return palette;
        }
        uint32_t segments[16]{};
        for (int i = 0; i < (*load)[0]; i++) {
            const Command& c = commands[i];
            if (((c.w0 >> 24) == 0xDB) && (((c.w0 >> 16) & 0xFF) == 0x06)) {
                segments[((c.w0 & 0xFFFF) / 4) & 0xF] = c.w1;
            }
        }
        const gpr from = image_address(commands[(*load)[0]].w1, segments);
        for (int32_t k = 0; (from != 0) && (k < 256); k++) {
            palette.push_back((uint16_t)MEM_HU(k * 2, from));
        }
        return palette;
    }

    // Paints soft patches on a picture with its sides (wide, SIDES_WIDE by SCREEN_H texels, made RGBA16, and drawn, where
    // there are any), each over those before it: as much of it as it has faded in by there, from nothing at its edge to
    // all of it soft pixels in, and all of it where there is nothing yet under it. An edge of the picture's top or bottom
    // doesn't fade.
    void paint_soft(Sides& sides, const std::vector<SoftPatch>& patches, std::vector<uint16_t>& wide,
                    std::vector<uint8_t>& drawn) {
        using Color = std::array<float, 3>;
        if (sides.bytes == 1) {
            for (uint16_t& texel : wide) {
                texel = sides.palette[texel & 0xFF];
            }
        }
        auto color = [](uint16_t texel) {
            return Color{(float)(texel >> 11), (float)((texel >> 6) & 31), (float)((texel >> 1) & 31)};
        };
        std::vector<Color> mixed(wide.size());
        std::vector<uint8_t> mixes(wide.size(), 0);
        for (const SoftPatch& patch : patches) {
            const float soft = (float)std::abs(patch.soft), half_w = patch.w / 2.0f, half_h = patch.h / 2.0f;
            for (int32_t y = std::max({0, -patch.y, -patch.to_y}); y < patch.h; y++) {
                const int32_t from_y = patch.y + y, to_y = patch.to_y + y;
                if ((from_y >= SCREEN_H) || (to_y >= SCREEN_H)) {
                    break;
                }
                for (int32_t x = std::max(0, -patch.x); (x < patch.w) && (patch.x + x < SCREEN_W); x++) {
                    const size_t from = from_y * SCREEN_W + patch.x + x;
                    // How many pixels in from its edge.
                    float in;
                    if (patch.soft < 0) {
                        in = (1.0f - std::hypot((x + 0.5f - half_w) / half_w, (y + 0.5f - half_h) / half_h)) *
                             std::min(half_w, half_h);
                    } else {
                        in = half_w - std::fabs(x + 0.5f - half_w);
                        in = (patch.to_y > 0) ? std::min(in, y + 0.5f) : in;
                        in = (patch.to_y + patch.h < SCREEN_H) ? std::min(in, patch.h - y - 0.5f) : in;
                    }
                    if (in <= 0.0f) {
                        continue;
                    }
                    float part = (soft > 0.0f) ? std::min(in / soft, 1.0f) : 1.0f;
                    part = part * part * (3.0f - 2.0f * part);
                    sides.used[from] = 1;
                    const uint16_t own_texel = sides.texels[from];
                    const uint16_t texel = (sides.bytes == 1) ? sides.palette[own_texel & 0xFF] : own_texel;
                    for (int32_t k = 0; sides.read[from] && (k < PATCH_MOST); k++) {
                        const int32_t to_x = patch.to_x + k * patch.step + x + SIDES_PAST;
                        if ((to_x >= 0) && (to_x < SIDES_WIDE)) {
                            const size_t to = to_y * SIDES_WIDE + to_x;
                            const int32_t own = to_x - SIDES_PAST;
                            const bool under = drawn[to] || ((own >= 0) && (own < SCREEN_W) &&
                                                             sides.read[to_y * SCREEN_W + own]);
                            if (!under || (part >= 1.0f)) {
                                wide[to] = texel;
                                mixes[to] = 0;
                            } else {
                                Color below = mixes[to] ? mixed[to] : color(wide[to]), above = color(texel);
                                for (int32_t c = 0; c < 3; c++) {
                                    mixed[to][c] = below[c] + (above[c] - below[c]) * part;
                                }
                                mixes[to] = 1;
                            }
                            drawn[to] = 1;
                        }
                        if (patch.step == 0) {
                            break;
                        }
                    }
                }
            }
        }
        // The mixed ones to RGBA16's 32 steps, every other pixel a little up and the rest down, as the games' paintings are
        // dithered, so no lines show where a step is.
        for (size_t i = 0; i < wide.size(); i++) {
            if (mixes[i]) {
                const float dither = (((i / SIDES_WIDE + i % SIDES_WIDE) & 1) != 0) ? 0.25f : -0.25f;
                uint16_t texel = 1;
                for (int32_t c = 0; c < 3; c++) {
                    texel |= (uint16_t)(std::clamp((int32_t)std::lround(mixed[i][c] + dither), 0, 31) << (11 - 5 * c));
                }
                wide[i] = texel;
            }
        }
        // Rows the game hasn't drawn of the picture (the last of Balloon Burst's, and those under the screen's bottom
        // while it is grown), and what pieces of them would be: as the row over them, in the columns with any piece.
        for (int32_t x = 0; x < SIDES_WIDE; x++) {
            bool any = false;
            for (int32_t y = 0; (y < SCREEN_H) && !any; y++) {
                any = drawn[y * SIDES_WIDE + x] != 0;
            }
            const int32_t own = x - SIDES_PAST;
            auto shown = [&](int32_t y) {
                return drawn[y * SIDES_WIDE + x] || ((own >= 0) && (own < SCREEN_W) && sides.read[y * SCREEN_W + own]);
            };
            for (int32_t y = 1; any && (y < SCREEN_H); y++) {
                if (!shown(y) && shown(y - 1)) {
                    wide[y * SIDES_WIDE + x] = wide[(y - 1) * SIDES_WIDE + x];
                    drawn[y * SIDES_WIDE + x] = 1;
                }
            }
        }
    }

    // The sides of the picture these rectangles draw, made from patches (picture_patches, of the table's own by rows)
    // and written to the game's memory, or nullptr where they can't be and its patches are drawn one by one: a format
    // strip_texels doesn't read, a picture drawn at another size than a texel for each of its pixels, no room for them,
    // or a place no patch covers short of the window's sides, half pixels of the 4:3 screen from its middle. Of two
    // patches over one another the last shows, or, of a picture drawn at one depth (at_one_depth; as last seen where it
    // can't tell), the first, and one of draw_patches' late ones over any before them.
    // Made from soft (picture_soft_patches) in their place where there are any (paint_soft), as far out as they go.
    const Sides* compose_sides(uint8_t* rdram, const std::vector<ScenePatch>& patches, float rows,
                               const std::vector<Command>& commands, const std::vector<TextureRect>& rects,
                               const std::vector<bool>& is_rect, float half, std::optional<bool> one_depth,
                               const std::vector<SoftPatch>& soft) {
        if (scene_sides_tables != std::pair{scene_patches, scene_soft}) {
            scene_sides.clear();
            scene_sides_bytes = 0;
            scene_sides_tables = {scene_patches, scene_soft};
        }
        auto known = std::find_if(scene_sides.begin(), scene_sides.end(), [&](const Sides& s) {
            return std::fabs(s.rows - rows) <= 2.0f;
        });
        if (known == scene_sides.end()) {
            scene_sides.push_back({});
            known = scene_sides.end() - 1;
            known->rows = rows;
            known->texels.assign(SCREEN_W * SCREEN_H, 0);
            known->read.assign(SCREEN_W * SCREEN_H, 0);
            known->used.assign(SCREEN_W * SCREEN_H, 0);
        }
        Sides& sides = *known;
        if (one_depth.has_value() && (*one_depth != sides.first_shows)) {
            sides.first_shows = *one_depth;
            sides.tried = false;
        }
        std::vector<StripTexels> sources = strip_texels(commands, rects, is_rect);
        std::vector<std::array<int32_t, 2>> strips;
        bool changed = false;
        for (size_t i = 0; i < sources.size(); i++) {
            if (!is_rect[i]) {
                continue;
            }
            const TextureRect& r = rects[i];
            const StripTexels& strip = sources[i];
            i += 2;
            int32_t step = (r.past != 0) ? STEP_ONE : r.dsdx, down = r.dtdy;
            float per_s = step * patched_scale / STEP_ONE;
            if ((strip.bytes == 0) || ((sides.bytes != 0) && (strip.bytes != sides.bytes)) ||
                (std::fabs(per_s - 1.0f) > 0.02f)) {
                return nullptr;
            }
            sides.bytes = strip.bytes;
            // The picture's pixels whose middles the rectangle covers.
            auto pixel = [&](float at, float origin) {
                return (int32_t)std::ceil((at / 4.0f - origin) / patched_scale - 0.5f);
            };
            int32_t left = std::max(pixel(r.ulx, patched_x), 0), right = std::min(pixel(r.lrx + r.past, patched_x), SCREEN_W);
            int32_t top = std::max(pixel(r.uly, patched_y), 0), bottom = std::min(pixel(r.lry + r.past, patched_y), SCREEN_H);
            // A rectangle that stops a pixel short of the picture's edge, which its tile goes on to.
            left = (left <= 2) ? 0 : left;
            right = (right >= SCREEN_W - 2) ? SCREEN_W : right;
            if ((left >= right) || (top >= bottom)) {
                continue;
            }
            strips.push_back({top, bottom});
            // Which texel of the strip a pixel is: a whole number off from it, by the texel at the rectangle's middle.
            // Its edges are rounded to the screen's pixels, a grown picture's strips each a row taller or shorter than
            // its texels are, and its step to a 1024th.
            float middle_x = (r.ulx + r.lrx + r.past) / 8.0f, middle_y = (r.uly + r.lry + r.past) / 8.0f;
            float at_s = (r.s + (middle_x * 4.0f - r.ulx) * step / 128.0f) / 32.0f - strip.first_s;
            float at_t = (r.t + (middle_y * 4.0f - r.uly) * down / 128.0f) / 32.0f - strip.first_t;
            float off_s = at_s - (middle_x - patched_x) / patched_scale, off_t = at_t - (middle_y - patched_y) / patched_scale;
            int32_t to_s = (int32_t)std::lround(off_s), to_t = (int32_t)std::lround(off_t);
            // Too near halfway between two to say: only for pixels not read yet, till the picture is at another size.
            bool sure = (std::fabs(off_s - to_s) <= 0.3f) && (std::fabs(off_t - to_t) <= 0.3f);
            for (int32_t y = top; y < bottom; y++) {
                // A row halfway between two strips, by this one's texels in the other.
                int32_t t = sure ? y + to_t : std::clamp(y + to_t, 0, std::max(strip.rows - 1, 0));
                if ((t < 0) || (t >= strip.rows)) {
                    continue;
                }
                for (int32_t x = left; x < right; x++) {
                    int32_t s = x + to_s;
                    if ((s < 0) || (s >= strip.columns)) {
                        continue;
                    }
                    uint16_t value = strip.texel(rdram, s, t);
                    size_t index = y * SCREEN_W + x;
                    if (!sides.read[index] || (sure && (sides.texels[index] != value))) {
                        changed = changed || !sides.made || (sides.used[index] != 0);
                        sides.read[index] = 1;
                        sides.texels[index] = value;
                    }
                }
            }
        }
        if (changed) {
            sides.tried = false;
        }
        if (!soft.empty() && (sides.bytes == 1)) {
            std::vector<uint16_t> palette = picture_palette(rdram, commands, is_rect);
            if (palette.empty() && sides.palette.empty()) {
                return nullptr;
            }
            if (!palette.empty() && (palette != sides.palette)) {
                sides.palette = std::move(palette);
                sides.tried = false;
            }
        }
        // A picture grown past the screen's top and bottom has rectangles for fewer of its rows: those of when it had
        // the most rows, and of those the most rectangles.
        auto covers = [](const std::vector<std::array<int32_t, 2>>& of) {
            int32_t first = SCREEN_H, last = 0;
            for (const auto& [from, to] : of) {
                first = std::min(first, from);
                last = std::max(last, to);
            }
            return std::max(last - first, 0);
        };
        int32_t now = covers(strips), most = covers(sides.strips);
        if ((now > most) || ((now == most) && (strips.size() > sides.strips.size()))) {
            sides.strips = strips;
            sides.tried = false;
        }
        if (!sides.tried) {
            sides.tried = true;
            sides.made = false;
            std::fill(sides.used.begin(), sides.used.end(), (uint8_t)0);
            // The picture with its sides, and where a patch was drawn, in the order draw_patches draws them.
            std::vector<uint16_t> wide(SIDES_WIDE * SCREEN_H, 0);
            std::vector<uint8_t> drawn(SIDES_WIDE * SCREEN_H, 0);
            for (int32_t y = 0; y < SCREEN_H; y++) {
                std::copy_n(&sides.texels[y * SCREEN_W], SCREEN_W, &wide[y * SIDES_WIDE + SIDES_PAST]);
            }
            sides.side_bytes = sides.bytes;
            if (!soft.empty()) {
                sides.side_bytes = 2;
                paint_soft(sides, soft, wide, drawn);
            }
            for (bool late : {false, true}) {
                for (const auto& [first, last] : sides.strips) {
                    for (const ScenePatch& patch : patches) {
                        // To the nearest whole pixel, and from halfway between two, the one above or left of it, so no
                        // row or column past the patch's comes along.
                        int32_t from_x = (int32_t)std::ceil(patch.x - 0.5f), from_y = (int32_t)std::ceil(patch.y - 0.5f);
                        int32_t width = (int32_t)std::lround(patch.w), height = (int32_t)std::lround(patch.h);
                        int32_t top = std::max({from_y, first, 0}), bottom = std::min({from_y + height, last, SCREEN_H});
                        int32_t dy = (int32_t)std::lround(patch.to_y) - from_y;
                        for (int32_t k = 0; (k < PATCH_MOST) && (top < bottom); k++) {
                            int32_t to_x = (int32_t)std::lround(patch.to_x + k * patch.step);
                            bool over = (bottom + dy > last) && (to_x + width > 0) && (to_x < SCREEN_W);
                            for (int32_t y = top; (over == late) && (y < bottom); y++) {
                                for (int32_t x = 0; x < width; x++) {
                                    int32_t sx = from_x + x, dx = to_x + x + SIDES_PAST;
                                    if ((sx < 0) || (sx >= SCREEN_W) || (dx < 0) || (dx >= SIDES_WIDE) || (y + dy < 0) ||
                                        (y + dy >= SCREEN_H) || !sides.read[y * SCREEN_W + sx] ||
                                        (sides.first_shows && (drawn[(y + dy) * SIDES_WIDE + dx] == (late ? 2 : 1)))) {
                                        continue;
                                    }
                                    sides.used[y * SCREEN_W + sx] = 1;
                                    wide[(y + dy) * SIDES_WIDE + dx] = sides.texels[y * SCREEN_W + sx];
                                    drawn[(y + dy) * SIDES_WIDE + dx] = late ? 2 : 1;
                                }
                            }
                            if (patch.step == 0.0f) {
                                break;
                            }
                        }
                    }
                }
            }
            // A pixel between two patches that neither covers, as the one on its left.
            auto shown = [&](int32_t x, int32_t y) {
                int32_t own = x - SIDES_PAST;
                return drawn[y * SIDES_WIDE + x] || ((own >= 0) && (own < SCREEN_W) && sides.read[y * SCREEN_W + own]);
            };
            for (int32_t y = 0; y < SCREEN_H; y++) {
                for (int32_t x = 1; x < SIDES_WIDE - 1; x++) {
                    if (!shown(x, y) && shown(x - 1, y) && shown(x + 1, y)) {
                        wide[y * SIDES_WIDE + x] = wide[y * SIDES_WIDE + x - 1];
                        drawn[y * SIDES_WIDE + x] = 1;
                    }
                }
            }
            sides.made = true;
            int32_t bytes = 0;
            for (int32_t n = 0; n < 2; n++) {
                Sides::Side& side = sides.side[n];
                // As far onto the picture as a patch reaches, and the rows any patch of this side is on.
                int32_t left = (n == 0) ? 0 : SIDES_WIDE, right = (n == 0) ? 0 : SIDES_WIDE, top = SCREEN_H, bottom = 0;
                for (int32_t y = 0; y < SCREEN_H; y++) {
                    for (int32_t x = (n == 0) ? 0 : SIDES_WIDE / 2; x < ((n == 0) ? SIDES_WIDE / 2 : SIDES_WIDE); x++) {
                        if (drawn[y * SIDES_WIDE + x]) {
                            left = std::min(left, x);
                            right = std::max(right, x + 1);
                            top = std::min(top, y);
                            bottom = std::max(bottom, y + 1);
                        }
                    }
                }
                side.width = side.height = 0;
                side.data.clear();
                if (top >= bottom) {
                    continue;
                }
                // Out from the picture for as long as every pixel is drawn on, or on the picture and read: a patch that
                // ends further out than those above and under it leaves a ragged edge.
                auto full = [&](int32_t x) {
                    for (int32_t y = top; y < bottom; y++) {
                        if (!shown(x, y)) {
                            return false;
                        }
                    }
                    return true;
                };
                int32_t edge = (n == 0) ? right : left;
                if (n == 0) {
                    while ((edge > left) && full(edge - 1)) {
                        edge--;
                    }
                    left = edge;
                } else {
                    while ((edge < right) && full(edge)) {
                        edge++;
                    }
                    right = edge;
                }
                if (left >= right) {
                    sides.made = false;
                    break;
                }
                // Its width a whole number of TMEM's words (8 bytes), a column over on its right, which for the left
                // side is the picture's next one, and its last row once more.
                int32_t words = 8 / sides.side_bytes;
                side.x = left - SIDES_PAST;
                side.y = top;
                side.width = ((right - left + 1) + words - 1) / words * words;
                side.height = bottom - top;
                side.data.assign(side.width * sides.side_bytes * (side.height + 1), 0);
                for (int32_t y = 0; y <= side.height; y++) {
                    for (int32_t x = 0; x < side.width; x++) {
                        int32_t from_x = std::min(left + x, SIDES_WIDE - 1), from_y = std::min(top + y, bottom - 1);
                        uint16_t value = wide[from_y * SIDES_WIDE + from_x];
                        if ((from_x >= SIDES_PAST) && (from_x < SIDES_PAST + SCREEN_W)) {
                            sides.used[from_y * SCREEN_W + from_x - SIDES_PAST] = 1;
                        }
                        // As the game's memory holds them, a big-endian word's bytes turned about.
                        int32_t at = (y * side.width + x) * sides.side_bytes;
                        if (sides.side_bytes == 2) {
                            side.data[at ^ 3] = (uint8_t)(value >> 8);
                            side.data[(at + 1) ^ 3] = (uint8_t)value;
                        } else {
                            side.data[at ^ 3] = (uint8_t)value;
                        }
                    }
                }
                bytes += (int32_t)side.data.size();
            }
            // At the end of the last list, each picture's before those of the pictures before it: where they were, unless
            // they grew.
            if (sides.made && (bytes > sides.kept)) {
                const gpr end = scene_patch_lists + (gpr)(PATCH_LISTS * scene_patch_commands * 8);
                int32_t others = scene_sides_bytes;
                if ((sides.kept > 0) && (sides.at == end - (gpr)scene_sides_bytes)) {
                    others -= sides.kept;
                }
                if (others + bytes > scene_patch_commands * 8) {
                    fprintf(stderr, "[hud] a scene's sides (the table at 0x%08X) need %d bytes, more than a list's %d\n",
                            (uint32_t)scene_patches, others + bytes, scene_patch_commands * 8);
                    sides.made = false;
                } else {
                    scene_sides_bytes = others + bytes;
                    sides.kept = bytes;
                    sides.at = end - (gpr)scene_sides_bytes;
                }
            }
            gpr at = sides.at;
            for (Sides::Side& side : sides.side) {
                side.at = at;
                at += (gpr)side.data.size();
            }
        }
        if (!sides.made) {
            return nullptr;
        }
        // The window's sides, in the picture's pixels.
        float window_left = (HALF - half - patched_x) / patched_scale, window_right = (HALF + half - patched_x) / patched_scale;
        const Sides::Side &on_left = sides.side[0], &on_right = sides.side[1];
        if (soft.empty() && (((on_left.height > 0) && (on_left.x > window_left)) ||
                             ((on_right.height > 0) && (on_right.x + on_right.width - 1 < window_right)))) {
            return nullptr;
        }
        for (const Sides::Side& side : sides.side) {
            uint8_t* to = rdram + (side.at - (gpr)(int32_t)0x80000000);
            if (!side.data.empty() && (std::memcmp(to, side.data.data(), side.data.size()) != 0)) {
                std::memcpy(to, side.data.data(), side.data.size());
            }
        }
        return &sides;
    }

    // The two sides of a picture (compose_sides), each in strips of as many rows as TMEM holds and a row over, where
    // the picture's pixels are: at its own place and scale (mp_hud_patches_picture), zoomed with it by zoom about
    // centre_y. tile and copy are its rectangles' own, and the modes and palette it is drawn by still set. whole is
    // whether the sides may take all of TMEM, the palette loaded again by the caller. over is whether they are drawn over
    // the picture where they lap over it even if it is drawn against the depth buffer, at their own depth
    // (at_one_depth): those of soft patches, which fade in there.
    void draw_sides(uint8_t* rdram, std::vector<Command>& out, const Sides& sides, float zoom, int32_t centre_y,
                    int32_t tile, bool copy, bool whole, bool over, gpr& list, int32_t& used) {
        const float middle = HALF * 4;
        const float scale = patched_scale * zoom;
        const int32_t step = std::max(1, (int32_t)std::lround(STEP_ONE / scale));
        auto across = [&](float x) { return (int32_t)std::lround(middle + ((patched_x + x * patched_scale) * 4.0f - middle) * zoom); };
        auto down = [&](float y) { return (int32_t)std::lround(centre_y + ((patched_y + y * patched_scale) * 4.0f - centre_y) * zoom); };
        // TMEM whole, or the half of it below the palette.
        const int32_t room = whole ? 4096 : 2048;
        std::vector<Command> pieces;
        if (over) {
            GfxCommand open[1];
            gEXPushOtherMode(&open[0]);
            pieces.push_back({0xE7000000u, 0});
            add(pieces, open, 1);
            // The render mode's Z_CMP off, and no palette.
            pieces.push_back({0xE2001B00u, 0});
            pieces.push_back({0xE3001001u, 0});
        }
        for (const Sides::Side& side : sides.side) {
            if (side.height == 0) {
                continue;
            }
            const int32_t row = side.width * sides.side_bytes, most = std::max(room / row - 1, 1);
            // All but the column over.
            const int32_t left = across((float)side.x), right = across((float)(side.x + side.width - 1));
            const uint32_t format = (sides.side_bytes == 2) ? 0x100000u : 0x480000u;
            const uint32_t settings = 0xF5000000u | format | ((uint32_t)(row / 8) << 9);
            for (int32_t y = 0; y < side.height; y += most) {
                int32_t rows = std::min(most, side.height - y);
                int32_t top = down((float)(side.y + y)), bottom = std::min(down((float)(side.y + y + rows)), SCREEN_H * 4);
                if ((top >= bottom) || (bottom <= 0)) {
                    continue;
                }
                uint32_t last = ((uint32_t)(side.width - 1) << 14) | ((uint32_t)rows << 2);
                pieces.push_back({0xE7000000u, 0});
                pieces.push_back({0xFD000000u | format | (uint32_t)(side.width - 1), (uint32_t)side.at + (uint32_t)(y * row)});
                pieces.push_back({settings, 0x07080200u});
                pieces.push_back({0xE6000000u, 0});
                pieces.push_back({0xF4000000u, 0x07000000u | last});
                pieces.push_back({0xE7000000u, 0});
                pieces.push_back({settings, ((uint32_t)tile << 24) | 0x00080200u});
                pieces.push_back({0xF2000000u, ((uint32_t)tile << 24) | last});
                // The texel at its edges, which are rounded to the quarter pixel.
                float from_x = ((middle + (left - middle) / zoom) / 4.0f - patched_x) / patched_scale - side.x;
                float from_y = ((centre_y + (top - centre_y) / zoom) / 4.0f - patched_y) / patched_scale - (side.y + y);
                int32_t past = copy ? 4 : 0;
                GfxCommand rect[3];
                gEXTextureRectangle(rect, G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, left, top, right - past, bottom - past, tile,
                                    (int32_t)std::lround(from_x * 32.0f), (int32_t)std::lround(from_y * 32.0f),
                                    copy ? step * 4 : step, step);
                add(pieces, rect, 3);
            }
        }
        if (over) {
            GfxCommand close[1];
            gEXPopOtherMode(&close[0]);
            pieces.push_back({0xE7000000u, 0});
            add(pieces, close, 1);
        }
        patch_pieces(rdram, out, pieces, list, used);
    }

    // The scene's shade (recomp_hud_scene_shade) past the 4:3 screen's sides, zoomed with its picture (by zoom), out to
    // half quarter pixels from the screen's middle: black columns a pixel of the 4:3 screen wide, each darker than the
    // one in from it, by less and less so that no edge shows where it is darkest, then one out to the window's side.
    // Each is a texture rectangle whose combiner takes the primitive colour alone, as a fill rectangle can't start left
    // of the screen; the modes and the colour it sets are put back.
    void draw_shade(uint8_t* rdram, std::vector<Command>& out, float zoom, float half, gpr& list, int32_t& used) {
        const float middle = HALF * 4;
        if ((scene_shade_dark <= 0.0f) || (half <= middle * zoom)) {
            return;
        }
        std::vector<Command> pieces;
        GfxCommand open[3];
        gEXPushOtherMode(&open[0]);
        gEXPushCombineMode(&open[1]);
        gEXPushPrimColor(&open[2]);
        pieces.push_back({0xE7000000u, 0});
        add(pieces, open, 3);
        // One cycle, no dither, blended by its own alpha over the picture (G_RM_XLU_SURF), and G_CC_PRIMITIVE.
        pieces.push_back({0xEF000CF0u, 0x00504240u});
        pieces.push_back({0xFCFFFFFFu, 0xFFFDF6FBu});
        const int32_t columns = (int32_t)std::ceil(scene_shade_width);
        for (int32_t i = 0; i < columns; i++) {
            float from = (middle + i * 4) * zoom, to = (i + 1 < columns) ? (middle + (i + 1) * 4) * zoom : half + 4.0f;
            if (from >= half) {
                break;
            }
            float left = 1.0f - (float)(i + 1) / columns;
            uint32_t alpha = (uint32_t)std::lround(255.0f * scene_shade_dark * (1.0f - left * left));
            pieces.push_back({0xE7000000u, 0});
            pieces.push_back({0xFA000000u, alpha});
            int32_t near = (int32_t)std::lround(from), far = (int32_t)std::lround(to);
            GfxCommand rect[3];
            gEXTextureRectangle(rect, G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, HALF * 4 - far, 0, HALF * 4 - near,
                                SCREEN_H * 4, 0, 0, 0, 0, 0);
            add(pieces, rect, 3);
            gEXTextureRectangle(rect, G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, HALF * 4 + near, 0, HALF * 4 + far,
                                SCREEN_H * 4, 0, 0, 0, 0, 0);
            add(pieces, rect, 3);
        }
        GfxCommand close[3];
        gEXPopPrimColor(&close[0]);
        gEXPopCombineMode(&close[1]);
        gEXPopOtherMode(&close[2]);
        pieces.push_back({0xE7000000u, 0});
        add(pieces, close, 3);
        patch_pieces(rdram, out, pieces, list, used);
    }

    // The commands from start to *gfx with each texture rectangle zoomed about the screen's centre by zoom (a scene's
    // about the line recomp_hud_scene_centre names, which is its middle unless a game says another), a picture's
    // until the screen's width reaches the window's (see the header): its edges as far from the centre as zoom times as
    // far, its texture stepped as much less a pixel, each edge's texel where the rectangle had it before, so strips that
    // met still meet. The whole under a scissor out to the window's sides and the screen's top and bottom, its rectangles
    // kept to their own shape (G_EX_ASPECT_ADJUST): RT64 by itself stretches a rectangle that covers the scissor's whole
    // width, and a picture drawn in strips as wide as the screen, zoomed, covers it with each, so it was stretched over
    // the window on top of its zoom (Mario Party 2's Looney Lumberjacks' river bank, zoomed 1.42 times in a 17:9 window,
    // drawn 2 times as wide, its tree and the cabin's left wall past the window's sides). pattern, in quarter pixels of
    // the 4:3 screen (0 for none), is how wide a pattern repeats across the picture's sides (recomp_hud_scene_pattern):
    // the pattern's width in from the picture's left edge is drawn again as far left as the window reaches, as many
    // times as reach it, and its width in from the right edge likewise to the right, so the pattern goes on past the
    // zoomed picture's sides where the window is wider than its widest. Each rectangle with a part in that width is
    // drawn again with that part alone, where the part is in each copy: a rectangle narrower than the pattern at the
    // edge, its copies the pattern's width each, took in texels left of its own, which its tile doesn't hold (Mario
    // Party 2's Toad in the Box's floor, a line of the other checker's colour at each copy's join, #354). Whether
    // there was one. A zoom of 1 is drawn only for a scene held whole at 4:3 (scene_zoom), kept to its 4:3 size and
    // its pattern on to the window's sides; any other picture no wider than the window is left as the game drew it. cut
    // says whether its tiles are cut (cut_past_edges): not a picture drawn uncut (mp_hud_zoomed_picture_end). drawn is
    // how wide and tall a sprite is on the screen before the zoom, for that cut (0 where it isn't known).
    bool zoom_to_sides(uint8_t* rdram, gpr gfx, gpr start, float zoom, int32_t pattern = 0, bool cut = true,
                       const std::array<float, 2>& drawn = {0.0f, 0.0f}) {
        gpr end = (int32_t)MEM_W(0, gfx);
        bool held = (zoom >= 1.0f) && (scene_zoom() == 1.0f);
        if ((start == 0) || (end <= start) || ((end - start) / 8 > FRONT_COMMANDS) || ((zoom <= 1.0f) && !held)) {
            return false;
        }
        int count = (end - start) / 8;
        // Zoomed as much as the scene is, it is the scene's picture or a piece of it, zoomed about the line the scene
        // is (recomp_hud_scene_centre); any other zoom about the screen's middle. A scene zoomed in pieces
        // (recomp_hud_scene_pieces) has each rectangle under a scissor of the game's zoomed about the middle of its
        // rows instead (below).
        bool scene_picture = (std::fabs(zoom - scene_zoom()) < 0.001f);
        bool pieces = scene_picture && scene_pieces;
        int32_t centre_y = scene_picture ? scene_centre : SCREEN_H * 2;
        std::vector<Command> commands(count);
        for (int i = 0; i < count; i++) {
            commands[i] = {(uint32_t)MEM_W(i * 8, start), (uint32_t)MEM_W(i * 8 + 4, start)};
        }
        std::vector<Command> out;
        GfxCommand open[5];
        gEXEnable(&open[0]);
        gEXPushScissor(&open[1]);
        gEXSetScissor(&open[2], NON_INTERLACE, G_EX_ORIGIN_CENTER, G_EX_ORIGIN_CENTER, -FRONT_WIDE - HALF, 0,
                      FRONT_WIDE + HALF, SCREEN_H);
        gEXSetRectAspect(&open[4], G_EX_ASPECT_ADJUST);
        add(out, open, 5);
        bool zoomed_any = false;
        // A scissor of the game's own between them, or one in a list it calls, keeps the scissor out to the window's
        // sides after it: Mario Party 2's Give Me a Brake! calls one that sets the 4:3 screen's (D_80108800), which cut
        // its zoomed desert back to 4:3's width.
        constexpr uint32_t G_DL = 0xDE;
        bool mirror = (pattern > 0) && scene_mirror;
        int32_t floor_top = (pattern > 0) ? scene_floor_top : 0;
        // The list of the floor's pieces this picture's are drawn in (0 till the first), and its commands so far.
        gpr floor_list = 0;
        int32_t floor_used = 0;
        // The rectangles first, each at the command it starts at, so a rectangle's copies can find the edges the
        // rectangles in its rows reach.
        std::vector<TextureRect> rects(count);
        std::vector<bool> is_rect(count, false);
        for (int i = 0; i < count; i++) {
            if (texture_rect(commands, i, rects[i])) {
                is_rect[i] = true;
                i += 2;
            }
        }
        if (cut) {
            cut_past_edges(commands, rects, is_rect, drawn);
        }
        // A picture at a place and scale of its own (mp_hud_patches_picture): each rectangle the game cut at the
        // screen's left edge, its texel there as far into the picture as it cut, from the picture's first texel again.
        for (int i = 0; scene_picture && (patched_rows > 0.0f) && (i < count); i++) {
            TextureRect& r = rects[i];
            if (is_rect[i] && (r.ulx == 0) && (r.lrx > 0) && (r.s > 0) && (r.dsdx > 0) && (r.past == 0)) {
                r.ulx = -(int32_t)std::lround(r.s * 128.0 / r.dsdx);
                r.s = 0;
            }
        }
        // Whether a rectangle in r's rows starts left of the screen.
        auto starts_left = [&](const TextureRect& r) {
            for (int i = 0; i < count; i++) {
                if (is_rect[i] && (rects[i].ulx < 0) && (rects[i].uly < r.lry) && (r.uly < rects[i].lry)) {
                    return true;
                }
            }
            return false;
        };
        // The scene's patches of this picture, and the list they are drawn in (0 till the first), with its commands so
        // far.
        std::vector<ScenePatch> patches;
        std::vector<SoftPatch> soft_patches;
        const Sides* sides = nullptr;
        gpr patch_list = 0;
        int32_t patch_used = 0;
        // Whether the picture is as wide as the screen. A narrower one has patches only where its hook names it
        // (mp_hud_patches_picture): Mario Party 3's Eatsa Pizza lays its pizza over the table as two pictures half the
        // screen's width and all its height, which the table's patches would be cut from too.
        bool whole = false;
        // The rectangles with patches still to draw once the picture is (draw_patches), and where the commands that
        // load each one's texels start: after the rectangle before it.
        std::vector<std::array<int, 2>> late;
        int load_from = 0;
        // None in a window that isn't wider than 4:3: a patch that laps over the picture's edge, for the two to meet
        // softly, would only change the picture there.
        if (scene_picture && ((scene_patch_count > 0) || (scene_soft_count > 0)) &&
            (picture_aspect() > 4.0f / 3.0f + 0.001f)) {
            int32_t first = INT32_MAX, last = INT32_MIN, from = INT32_MAX, to = INT32_MIN;
            for (int i = 0; i < count; i++) {
                if (is_rect[i]) {
                    first = std::min(first, rects[i].uly);
                    last = std::max(last, rects[i].lry + rects[i].past);
                    from = std::min(from, rects[i].ulx);
                    to = std::max(to, rects[i].lrx + rects[i].past);
                }
            }
            whole = (from <= 0) && (to >= (SCREEN_W - 1) * 4);
            if ((first < last) && (whole || (patched_rows > 0.0f))) {
                float rows = (patched_rows > 0.0f) ? patched_rows : (last - first) / 4.0f;
                soft_patches = picture_soft_patches(rdram, rows);
                if (soft_patches.empty()) {
                    patches = picture_patches(rdram, rows);
                }
                if (!soft_patches.empty() || ((int32_t)patches.size() >= SIDES_LEAST)) {
                    sides = compose_sides(rdram, patches, rows, commands, rects, is_rect,
                                          SCREEN_H * 0.5f * picture_aspect() / zoom,
                                          at_one_depth(rdram, start, commands, is_rect), soft_patches);
                }
                if (sides == nullptr) {
                    // Soft ones, where the sides can't be composed from them, drawn as they are.
                    for (const SoftPatch& p : soft_patches) {
                        patches.push_back({rows, (float)p.x, (float)p.y, (float)p.w, (float)p.h, (float)p.to_x,
                                           (float)p.to_y, (float)p.step});
                    }
                }
            }
        }
        // The tallest piece under a scissor of the game's, for piece_shift.
        int32_t tallest_top = 0, tallest_bottom = 0;
        for (int i = 0; i < count; i++) {
            if (!is_rect[i]) {
                out.push_back(commands[i]);
                uint32_t op = commands[i].w0 >> 24;
                // In a scene zoomed in pieces, a scissor of the game's names the piece the rectangles after it are
                // drawn in: they are zoomed about the middle of its rows (10.2, as the quarter pixels here are), and
                // the scissor out to the window's sides keeps those rows, so a piece's zoomed picture stays out of the
                // pieces beside it.
                if (pieces && (op == G_SETSCISSOR)) {
                    int32_t top = (int32_t)(commands[i].w0 & 0xFFF), bottom = (int32_t)(commands[i].w1 & 0xFFF);
                    if (bottom > top) {
                        if (bottom - top > tallest_bottom - tallest_top) {
                            tallest_top = top;
                            tallest_bottom = bottom;
                        }
                        centre_y = piece_centre(top, bottom);
                        gEXSetScissor(&open[2], NON_INTERLACE, G_EX_ORIGIN_CENTER, G_EX_ORIGIN_CENTER,
                                      -FRONT_WIDE - HALF, top / 4, FRONT_WIDE + HALF, (bottom + 3) / 4);
                    }
                }
                if ((op == G_DL) || (op == G_SETSCISSOR)) {
                    add(out, &open[2], 2);
                }
                continue;
            }
            const TextureRect& r = rects[i];
            i += 2;
            int32_t lrx = r.lrx, lry = r.lry, tile = r.tile, ulx = r.ulx, uly = r.uly, s = r.s, t = r.t, dsdx = r.dsdx,
                    dtdy = r.dtdy, past = r.past;
            bool copy = (past != 0);
            int32_t step = copy ? STEP_ONE : dsdx;
            int32_t left = zoomed(ulx, HALF * 4, zoom);
            int32_t top = zoomed(uly, centre_y, zoom);
            int32_t right = zoomed(lrx + past, HALF * 4, zoom) - past;
            // One ending a pixel short of the screen's right edge, its last pixel left out in 1-cycle mode (x 0 to
            // 319), reaches it zoomed, its texture stepped on into that pixel: the scene's black starts at the zoomed
            // screen's edge, and the column between showed what the picture hides at 4:3 but in its last pixel, there
            // under a TV's edge. Mario Party 2's Balloon Burst draws its platforms and pumps so (func_8007A7FC_7B3FC),
            // and the shards of the burst balloon, which stop behind the picture, stood in a strip a zoomed pixel wide
            // at the scene's right edge, zoomed 1.34 times in a 17:9 window, till the winners' banner
            // (n64hub/mario-party-2-recomp#317). It reaches on to the next whole pixel: the black is a fill rectangle,
            // which starts on one (374 there, the zoomed edge at 373.5), and the shards still stood in the half pixel
            // between. A pattern's copies go on from where it ends instead (below). Nor a picture drawn uncut that starts
            // left of the screen in its rows: it was moved there whole and ends where it ends, at this column in one
            // game frame and at another in the next. Mario Party 3's Toadstool Titan shakes its room so as a player hits
            // the wall, and in the frames its right edge passed this column its last tiles were drawn 2 pixels wider
            // than in the frames beside them, so RT64 didn't pair them and they stood apart from the rest of the room
            // in the frames between, a black line along them (n64hub/mario-party-trinity-recomp#801).
            // One ending on the screen's right edge itself (x 320) reaches on to that whole pixel too: Mario Party 3's
            // Thwomp Pull, zoomed to 1.78 in a 17:9 window, ends its sky at 373.5, and in the half pixel to the black an
            // older picture showed beside the sky, a flickering sliver 3 to 5 pixels wide at 4096x2160
            // (n64hub/mario-party-trinity-recomp#996).
            if (!copy && (pattern <= 0) && ((lrx == (SCREEN_W - 1) * 4) || (lrx == SCREEN_W * 4)) &&
                (cut || !starts_left(r))) {
                right = (zoomed(SCREEN_W * 4, HALF * 4, zoom) + 3) & ~3;
            }
            // Nor does one that starts on the screen's left edge start inside the window: zoomed to 1.78 it started at
            // -53.25, a quarter pixel's rounding inside a 16:9 window's -53.33, and the window's first column (three at
            // 4K) was left with an older picture, Thwomp Pull's a white and green line down its sky's left side. It
            // starts on the whole pixel before, which the window cuts, or the black covers, drawn over it from the
            // next.
            if (!copy && (pattern <= 0) && (ulx == 0) && (cut || !starts_left(r))) {
                left &= ~3;
            }
            int32_t bottom = zoomed(lry + past, centre_y, zoom) - past;
            int32_t new_dsdx = (int32_t)std::lround(dsdx / zoom);
            int32_t new_dtdy = (int32_t)std::lround(dtdy / zoom);
            // Its texel at its zoomed left edge (zoomed_texel), RT64's steps across it 4 times smaller in copy mode, as
            // it draws one, and its right edge taking in the pixel it is on; at its top edge, the one the game's
            // rectangle drew at the place that edge is zoomed from (s10.5 from s5.10 a pixel, a quarter pixel at a time).
            int32_t new_s =
                zoomed_texel(ulx, s, step, left, right, copy ? (new_dsdx >> 2) : new_dsdx, HALF * 4, zoom, copy);
            float from_y = centre_y + (top - centre_y) / zoom;
            int32_t new_t = (int32_t)std::lround(t + (from_y - uly) * dtdy / 128.0f);
            GfxCommand zoomed_rect[3];
            gEXTextureRectangle(zoomed_rect, G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, left, top, right, bottom, tile, new_s,
                                new_t, new_dsdx, new_dtdy);
            add(out, zoomed_rect, 3);
            zoomed_any = true;
            if (!patches.empty() && (sides == nullptr)) {
                if (draw_patches(rdram, out, patches, r, zoom, centre_y, SCREEN_H * 2.0f * picture_aspect(),
                                 patch_list, patch_used)) {
                    late.push_back({load_from, i - 2});
                }
                load_from = i + 1;
            }
            if (pattern <= 0) {
                continue;
            }
            // The copies of the pattern at the picture's sides, each the pattern's width zoomed, out to the window's
            // sides: the pattern's width in from the left edge the rectangles in these rows reach (x 0, or left of it
            // drawn uncut) drawn again to the left, and in from the right edge they reach to the right, of which this
            // rectangle draws its own part, where it is in each copy. That edge may be a pixel short of the screen's
            // right edge, its last pixel left out in 1-cycle mode, as Speed Hockey's rink's (x 0 to 319): the copies go
            // on from where it ends, the pattern unbroken. One past the screen's right edge is taken as there: Mario
            // Party 2's Toad in the Box lays its stage in 41-pixel tiles 40 apart, the right column's to x 321, and the
            // copies of the column past the screen showed as a line of the floor's other colour at each join
            // (n64hub/mario-party-2-recomp#354). The rectangle itself is drawn whole, that column under its first copy:
            // drawn cut short, RT64 stepped its texels a window pixel off where they fall at 4:3.
            int32_t edge_left = 0, edge_right = (SCREEN_W - 1) * 4;
            bool on_left = (ulx < pattern), on_right = (lrx + past > edge_right - pattern);
            bool reach_left = false, reach_right = false;
            if (on_left || on_right) {
                for (int j = 0; j < count; j++) {
                    if (!is_rect[j]) {
                        continue;
                    }
                    const TextureRect& q = rects[j];
                    if ((q.uly >= lry + past) || (uly >= q.lry + q.past)) {
                        continue;
                    }
                    if (q.ulx <= 0) {
                        edge_left = reach_left ? std::min(edge_left, q.ulx) : q.ulx;
                        reach_left = true;
                    }
                    if (q.lrx + q.past >= (SCREEN_W - 1) * 4) {
                        int32_t q_right = std::min(q.lrx + q.past, SCREEN_W * 4);
                        edge_right = reach_right ? std::max(edge_right, q_right) : q_right;
                        reach_right = true;
                    }
                }
            }
            float half = SCREEN_H * 2.0f * picture_aspect();
            float across = pattern * zoom;
            // Each copy k of the part of this rectangle from x from to x to (quarter pixels of the 4:3 screen, in the
            // pattern's width at an edge), shift quarter pixels across from where it is, zoomed with the picture.
            // Over a floor (recomp_hud_scene_sides), the copies stop at its first row.
            int32_t copy_bottom = bottom;
            if (floor_top > 0) {
                copy_bottom = std::min(bottom, zoomed(floor_top * 4, centre_y, zoom));
            }
            // Each copy k of the part of this rectangle from x from to x to (quarter pixels of the 4:3 screen, in the
            // pattern's width at the edge at x edge), shift quarter pixels across from where it is, zoomed with the
            // picture. Mirrored, each odd copy is turned about the edge between it and the one before it, its texture
            // run backwards, so the pattern goes on as in a mirror from the picture's side (Toad in the Box's curtains,
            // folds that stepped at each copy's join, #354): the copies' edge 2 edge + (k - 1) shift from the part's.
            auto draw_copies = [&](int32_t from, int32_t to, int32_t edge, int32_t shift, int32_t copies) {
                if ((from >= to) || (copies <= 0) || (top >= copy_bottom)) {
                    return;
                }
                for (int32_t k = 1; k <= copies; k++) {
                    GfxCommand copy_rect[3];
                    if (mirror && !copy && ((k % 2) == 1)) {
                        // Its texel at its zoomed left edge: the one left of the place that edge is turned from, the
                        // texel a pixel's step in from it, as a rectangle turned samples it.
                        int32_t turn = 2 * edge + (k - 1) * shift;
                        int32_t copy_left = zoomed(turn - to, HALF * 4, zoom);
                        float copy_from = turn - (HALF * 4 + (copy_left - HALF * 4) / zoom);
                        int32_t copy_s =
                            (int32_t)std::lround(s + (copy_from - ulx) * step / 128.0f - new_dsdx / 32.0f);
                        gEXTextureRectangle(copy_rect, G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, copy_left, top,
                                            zoomed(turn - from, HALF * 4, zoom), copy_bottom, tile, copy_s, new_t,
                                            -new_dsdx, new_dtdy);
                    } else {
                        // Its texel at its zoomed left edge: the one at the place that edge is zoomed from,
                        // shifted back.
                        int32_t copy_left = zoomed(from + k * shift, HALF * 4, zoom);
                        float copy_from = HALF * 4 + (copy_left - HALF * 4) / zoom - k * shift;
                        int32_t copy_s = (int32_t)std::lround(s + (copy_from - ulx) * step / 128.0f);
                        gEXTextureRectangle(copy_rect, G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, copy_left, top,
                                            zoomed(to + k * shift, HALF * 4, zoom) - past, copy_bottom, tile, copy_s,
                                            new_t, new_dsdx, new_dtdy);
                    }
                    add(out, copy_rect, 3);
                }
            };
            if (on_left && reach_left) {
                int32_t at = zoomed(edge_left, HALF * 4, zoom);
                int32_t copies = std::clamp((int32_t)std::ceil((at - (HALF * 4 - half)) / across), 0, PATTERN_MOST);
                draw_copies(std::max(ulx, edge_left), std::min(lrx + past, edge_left + pattern), edge_left, -pattern,
                            copies);
            }
            if (on_right && reach_right) {
                int32_t at = zoomed(edge_right, HALF * 4, zoom);
                int32_t copies = std::clamp((int32_t)std::ceil((HALF * 4 + half - at) / across), 0, PATTERN_MOST);
                draw_copies(std::max(ulx, edge_right - pattern), std::min(lrx + past, edge_right), edge_right, pattern,
                            copies);
            }
            if ((floor_top > 0) && !copy) {
                floor_pieces(rdram, out, r, zoom, centre_y, half, floor_top, floor_list, floor_used);
            }
        }
        for (const auto& [from, at] : late) {
            for (int i = from; i < at; i++) {
                if ((commands[i].w0 >> 24) != G_SETSCISSOR) {
                    out.push_back(commands[i]);
                }
            }
            draw_patches(rdram, out, patches, rects[at], zoom, centre_y, SCREEN_H * 2.0f * picture_aspect(), patch_list,
                         patch_used, true);
        }
        if (sides != nullptr) {
            // Then the last rectangle's texels loaded again, for what the game draws from them next.
            int last = count - 1;
            while (!is_rect[last]) {
                last--;
            }
            // Sides in 16-bit colour of a picture of colour indices leave its palette's half of TMEM alone, or take that
            // too where its commands say how to load it again.
            const std::optional<std::array<int, 2>> palette = palette_load(commands, is_rect);
            const bool indices = (sides->bytes == 1), again = indices && (sides->side_bytes == 2) && palette;
            draw_sides(rdram, out, *sides, zoom, centre_y, rects[last].tile, rects[last].past != 0, !indices || again,
                       !soft_patches.empty(), patch_list, patch_used);
            if (again) {
                out.push_back({0xE7000000u, 0});
                for (int i = (*palette)[0]; i <= (*palette)[1]; i++) {
                    out.push_back(commands[i]);
                }
                out.push_back({0xE7000000u, 0});
            }
            for (int i = last - 1; (i >= 0) && ((i < 2) || !is_rect[i - 2]); i--) {
                load_from = i;
            }
            // The image and the two tiles the sides were loaded by, where the game set them before that.
            const uint32_t tile = (uint32_t)rects[last].tile;
            std::array<int, 4> before = {-1, -1, -1, -1};
            for (int i = 0; i < load_from; i++) {
                uint32_t op = commands[i].w0 >> 24, of = (commands[i].w1 >> 24) & 7;
                if (is_rect[i]) {
                    i += 2;
                } else if (op == 0xFD) {
                    before[0] = i;
                } else if ((op == 0xF5) && (of == 7)) {
                    before[1] = i;
                } else if ((op == 0xF5) && (of == tile)) {
                    before[2] = i;
                } else if ((op == 0xF2) && (of == tile)) {
                    before[3] = i;
                }
            }
            for (int i : before) {
                if (i >= 0) {
                    out.push_back(commands[i]);
                }
            }
            for (int i = load_from; i < last; i++) {
                if ((commands[i].w0 >> 24) != G_SETSCISSOR) {
                    out.push_back(commands[i]);
                }
            }
        }
        if ((!patches.empty() || !soft_patches.empty()) && whole) {
            draw_shade(rdram, out, zoom, SCREEN_H * 2.0f * picture_aspect(), patch_list, patch_used);
        }
        if (pieces && (tallest_bottom > tallest_top)) {
            piece_shift_now = piece_shift(tallest_top, tallest_bottom, zoom);
        }
        if (scene_picture) {
            patched_rows = patched_x = patched_y = 0.0f;
            patched_scale = 1.0f;
        }
        if (!zoomed_any) {
            return false;
        }
        GfxCommand close[2];
        gEXPopScissor(&close[0]);
        gEXSetRectAspect(&close[1], G_EX_ASPECT_AUTO);
        add(out, close, 2);
        for (size_t i = 0; i < out.size(); i++) {
            MEM_W((int32_t)(i * 8), start) = (int32_t)out[i].w0;
            MEM_W((int32_t)(i * 8 + 4), start) = (int32_t)out[i].w1;
        }
        MEM_W(0, gfx) = (int32_t)(start + (gpr)(out.size() * 8));
        return true;
    }

    // The most copies of a picture tile_to_sides draws on each side: a window up to 12 times as wide as it is tall
    // (FRONT_WIDE) needs 8 of one the screen's width.
    constexpr int32_t TILES_MOST = 8;

    // The commands from start to *gfx with each texture rectangle drawn again as far left and right as the whole
    // picture's width, as many times as reach the window's sides, at its own size (see the header), all of them under
    // a scissor out to the window's sides from top to bottom (quarter pixels). The rectangles are aligned by dx and dy
    // (quarter pixels) back from where they are written (mp_hud_view_picture_start's gEXSetRectAlign), and each copy is
    // RT64's extended one (gEXTextureRectangle), which that alignment doesn't move, drawn where its own is. width is the
    // picture's, in quarter pixels: its rectangles may end a pixel short of it (func_8004BCE4_main's right edge is the
    // picture's last pixel, left out in 1-cycle mode, where a rectangle's right edge is), so each is drawn a pixel
    // wider, its own too, for no gap to show before the copy beside it. Nothing is added in a window no wider than the
    // picture. Whether there was.
    bool tile_to_sides(uint8_t* rdram, gpr gfx, gpr start, float width, int32_t dx, int32_t dy, int32_t top,
                       int32_t bottom) {
        gpr end = (int32_t)MEM_W(0, gfx);
        if ((start == 0) || (end <= start) || ((end - start) / 8 > FRONT_COMMANDS) || !(width >= 4.0f)) {
            return false;
        }
        int count = (end - start) / 8;
        std::vector<Command> commands(count);
        for (int i = 0; i < count; i++) {
            commands[i] = {(uint32_t)MEM_W(i * 8, start), (uint32_t)MEM_W(i * 8 + 4, start)};
        }
        auto is_rect = [&](int i) {
            return ((commands[i].w0 >> 24) == G_TEXRECT) && (i + 2 < count) &&
                   ((commands[i + 1].w0 >> 24) == G_RDPHALF_1) && ((commands[i + 2].w0 >> 24) == G_RDPHALF_2);
        };
        // How much wider a rectangle is drawn: none in copy mode (4 texels a pixel), which takes in the pixel its right
        // edge is on.
        auto wider = [&](int i) { return ((int16_t)(commands[i + 2].w1 >> 16) == 4 * STEP_ONE) ? 0 : 4; };
        int32_t left = INT32_MAX;
        for (int i = 0; i < count; i++) {
            if (is_rect(i)) {
                left = std::min(left, (int32_t)((commands[i].w1 >> 12) & 0xFFF) - dx);
                i += 2;
            }
        }
        if (left == INT32_MAX) {
            return false;
        }
        float half = SCREEN_H * 2.0f * picture_aspect();
        int32_t on_left = std::clamp((int32_t)std::ceil((left - (HALF * 4 - half)) / width), 0, TILES_MOST);
        int32_t on_right = std::clamp((int32_t)std::ceil((HALF * 4 + half - left - width) / width), 0, TILES_MOST);
        if ((on_left == 0) && (on_right == 0)) {
            return false;
        }
        std::vector<Command> out;
        GfxCommand open[4];
        gEXEnable(&open[0]);
        gEXPushScissor(&open[1]);
        gEXSetScissor(&open[2], NON_INTERLACE, G_EX_ORIGIN_CENTER, G_EX_ORIGIN_CENTER, -FRONT_WIDE - HALF, top / 4,
                      FRONT_WIDE + HALF, bottom / 4);
        add(out, open, 4);
        for (int i = 0; i < count; i++) {
            if (!is_rect(i)) {
                out.push_back(commands[i]);
                continue;
            }
            const Command* rect = &commands[i];
            int32_t lrx = std::min((int32_t)((rect[0].w0 >> 12) & 0xFFF) + wider(i), 0xFFF);
            out.push_back({(rect[0].w0 & 0xFF000FFFu) | ((uint32_t)lrx << 12), rect[0].w1});
            out.push_back(rect[1]);
            out.push_back(rect[2]);
            i += 2;
            lrx -= dx;
            int32_t lry = (rect[0].w0 & 0xFFF) - dy;
            int32_t tile = (rect[0].w1 >> 24) & 0x7;
            int32_t ulx = ((rect[0].w1 >> 12) & 0xFFF) - dx;
            int32_t uly = (rect[0].w1 & 0xFFF) - dy;
            int32_t s = (int16_t)(rect[1].w1 >> 16);
            int32_t t = (int16_t)(rect[1].w1 & 0xFFFF);
            int32_t dsdx = (int16_t)(rect[2].w1 >> 16);
            int32_t dtdy = (int16_t)(rect[2].w1 & 0xFFFF);
            for (int32_t k = -on_left; k <= on_right; k++) {
                if (k == 0) {
                    continue;
                }
                int32_t along = (int32_t)std::lround(k * width);
                GfxCommand tiled[3];
                gEXTextureRectangle(tiled, G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, ulx + along, uly, lrx + along, lry, tile,
                                    s, t, dsdx, dtdy);
                add(out, tiled, 3);
            }
        }
        GfxCommand close[1];
        gEXPopScissor(&close[0]);
        add(out, close, 1);
        for (size_t i = 0; i < out.size(); i++) {
            MEM_W((int32_t)(i * 8), start) = (int32_t)out[i].w0;
            MEM_W((int32_t)(i * 8 + 4), start) = (int32_t)out[i].w1;
        }
        MEM_W(0, gfx) = (int32_t)(start + (gpr)(out.size() * 8));
        return true;
    }

    // Where the picture mp_hud_front_picture_start started is in the display list, 0 for none.
    gpr front_start = 0;
    // Where the picture mp_hud_zoomed_picture_start started is in the display list, 0 for none.
    gpr zoomed_start = 0;
    // Whether a scene mp_hud_uncut_start started is drawn inside that picture (see mp_hud_zoomed_picture_end).
    bool zoomed_uncut = false;
    // Where the scene mp_hud_rescaled_end last looked at started in the display list (0 for none), and whether it was
    // rescaled there, its tiles turned the other way: a zoomed picture drawn from there (mp_hud_zoomed_picture_end) is
    // that scene.
    gpr rescaled_span = 0;
    bool rescaled_turned = false;

    // A picture a game draws in its own code from start to end with each tile sized at row 0 whatever rows the
    // LoadTile before it loaded, or a row or a column past the rows and columns that load filled, sized at those rows
    // and columns, and the t of each texture rectangle drawn from it as many rows on, so each draws the same texels (a
    // tile samples t less its top row). Mario Party 2's Archer-ival draws its brick wall and bushes, a colour-indexed
    // picture 192 by 40 (func_80102BC0_1817E0_Archerival), as 5 strips of 8 rows, each loaded into TMEM's first rows
    // and drawn from t 0 of a tile sized from row 0 to row 8 and column 0 to 192: with Texture Filtering at Original,
    // RT64 filtered each strip's last row with a 9th that no load filled, which held what the targets drawn before it
    // had loaded there, a line at every join, dark or in the targets' colours, changing as each was hit (#318 in that
    // game); and join_strips joined none of it, each strip's rows not reading as going on from the last's (next_rows).
    // Sized at the rows each load filled, its strips go on from each other in the picture and are joined. Left as drawn
    // where a rectangle drawn from a moved tile is anything but a texture rectangle or its t would not fit, and a tile
    // that wraps, mirrors or samples other TMEM than its load filled is not moved.
    void loaded_sizes(uint8_t* rdram, gpr start, gpr end) {
        if ((start == 0) || (end <= start) || ((end - start) / 8 > SPRITE_COMMANDS)) {
            return;
        }
        int count = (end - start) / 8;
        std::vector<Command> commands(count);
        for (int i = 0; i < count; i++) {
            commands[i] = {(uint32_t)MEM_W(i * 8, start), (uint32_t)MEM_W(i * 8 + 4, start)};
        }
        Command tiles[8]{}, load{};
        // How many rows on each tile's size was moved, so its rectangles' t go as far.
        int32_t moved[8]{};
        bool changed = false;
        for (int i = 0; i < count; i++) {
            Command& c = commands[i];
            uint32_t op = c.w0 >> 24;
            if ((op == 0xF4) || (op == 0xF3) || (op == 0xF0)) {
                load = (op == 0xF4) ? c : Command{};
            } else if (op == 0xF5) {
                tiles[(c.w1 >> 24) & 7] = c;
            } else if (op == 0xF2) {
                int tile = (c.w1 >> 24) & 7;
                moved[tile] = 0;
                const Command& loaded = tiles[(load.w1 >> 24) & 7];
                const Command& drawn = tiles[tile];
                int32_t first = first_row(c), last = last_row(c), from = first_row(load), to = last_row(load);
                uint32_t left = (c.w0 >> 12) & 0xFFF, right = (c.w1 >> 12) & 0xFFF;
                uint32_t load_left = (load.w0 >> 12) & 0xFFF, load_right = (load.w1 >> 12) & 0xFFF;
                if ((load.w0 == 0) || (first < 0) || (last < 0) || (from < 0) || (to < from) ||
                    ((first != 0) && (first != from)) || (last - first < to - from) || (last - first > to - from + 1) ||
                    (left != load_left) || (right < load_right) || (right > load_right + 4) || (drawn.w0 == 0) ||
                    (texel_bits(drawn) != texel_bits(loaded)) || (row_bytes(drawn) != row_bytes(loaded)) ||
                    ((drawn.w0 & 0x1FF) != (loaded.w0 & 0x1FF)) || ((drawn.w1 & (MASK_S | MASK_T)) != 0)) {
                    continue;
                }
                Command sized = with_rows(c, from, to);
                sized.w1 = (sized.w1 & ~0xFFF000u) | (load_right << 12);
                changed = changed || !same(sized, c);
                c = sized;
                moved[tile] = from - first;
            } else if ((op == 0xE4) || (op == 0xE5)) {
                int32_t rows = moved[(c.w1 >> 24) & 7];
                if (rows == 0) {
                    continue;
                }
                if ((op == 0xE5) || (i + 1 >= count) || ((commands[i + 1].w0 >> 24) != 0xE1)) {
                    return;
                }
                int32_t t = (int16_t)(commands[i + 1].w1 & 0xFFFF) + rows * TEXEL;
                if (t > INT16_MAX) {
                    return;
                }
                commands[i + 1].w1 = (commands[i + 1].w1 & 0xFFFF0000u) | (uint16_t)t;
                i++;
            } else if ((op >= 0x01) && (op <= 0x07)) {
                // Triangles (F3DEX2's G_VTX to G_TRI2), whose texture coordinates aren't moved, drawn from a moved tile.
                for (int32_t rows : moved) {
                    if (rows != 0) {
                        return;
                    }
                }
            }
        }
        if (!changed) {
            return;
        }
        for (int i = 0; i < count; i++) {
            MEM_W(i * 8, start) = (int32_t)commands[i].w0;
            MEM_W(i * 8 + 4, start) = (int32_t)commands[i].w1;
        }
    }

    // A picture a game draws in its own code from start to *gfx, each tile sized at the rows its load filled
    // (loaded_sizes), joined (join_strips, edged; laid unless it is zoomed, mp_hud_picture_end says why) and unpaired
    // from the frame before where its strips lie otherwise against each other, as a sprite's picture behind the scene
    // is, by its first texture image; turned as unpair_rescaled says.
    void join_own_picture(uint8_t* rdram, gpr gfx, gpr start, bool laid, bool turned = false) {
        gpr end = (int32_t)MEM_W(0, gfx);
        loaded_sizes(rdram, start, end);
        for (gpr at = start; (start != 0) && (at < end) && ((at - start) / 8 < SPRITE_COMMANDS); at += 8) {
            if (((uint32_t)MEM_W(0, at) >> 24) == 0xFD) {
                join_strips(rdram, gfx, start, (int32_t)MEM_W(4, at), false, laid, false, true, turned);
                return;
            }
        }
    }
}

// A picture as wide as the screen that a function draws in its own code, zoomed to the window's sides while a 4:3
// picture's sides are the scene's own (recomp_hud_picture_sides 2), or as much as a scene zoomed whole is
// (recomp_hud_scene_zoom; see the header).
extern "C" void mp_hud_zoomed_picture_start(uint8_t* rdram, gpr gfx) {
    bool zoomed = (scene_zoom() > 0.0f) || (picture_4x3 && (picture_sides == SIDES_FILLED));
    zoomed_start = zoomed ? (gpr)(int32_t)MEM_W(0, gfx) : 0;
    zoomed_uncut = false;
}

extern "C" void mp_hud_zoomed_picture_end(uint8_t* rdram, gpr gfx) {
    gpr start = zoomed_start;
    zoomed_start = 0;
    // Joined first, not laid, as a picture mp_hud_picture_end zooms is: zoom_to_sides zooms the joins with the strips, so they
    // still meet. Unjoined, with Texture Filtering at Original, each strip's edge row was filtered with a row past
    // what it loaded: Mario Party 2's Archer-ival draws its brick wall and the bushes before it over the 3D in strips,
    // zoomed to 1.5, and a line ran across them at every join, dark or in the colours of the targets drawn before
    // them, changing as each target was hit (#318 in that game; loaded_sizes says how its strips are joined).
    // A picture a scene unpaired whole (mp_hud_rescaled_end, from the same hook just before) has its strips not turned
    // again in a frame the scene was rescaled in: unpair_tile turns a tile one way and back the other, so where both
    // turned it, it was drawn as in the frame before and RT64 paired it. Mario Party 3's Toadstool Titan, zoomed to the
    // window's sides, zooming in on the winner: the strips its zoom turned back were drawn between the two sizes in the
    // frames between the game's and those it didn't at the new one, a black line between them down the left and along
    // the top (n64hub/mario-party-3-recomp#412). In the frames it was not rescaled in, its strips unpair it as any
    // other's do where they lie otherwise: left paired there too, a line ran down its left wall in a frame between.
    // A picture drawn uncut inside it (mp_hud_uncut_start after this one's start) is only zoomed: the uncut scene pairs
    // each of its rectangles with its own of the frame before, a split screen's pieces each with its own, and joining
    // it unpaired it whole (unpair_rescaled) in every game frame its strips' texels moved, as they do while it scrolls.
    // Mario Party 3's Vine With Me, zoomed to 1.55: its jungle, vines and the band between its halves were drawn at
    // the game's frame rate while it scrolled, between its 3D drawn smoothly, and that turn of its tiles turned the
    // lower half's back from mp_hud_uncut_split's, so as a player fell in a piranha plant's pit the lower half's canopy
    // was paired with the upper's again, whole columns of it slid most of a strip's width in the frames between
    // (n64hub/mario-party-3-recomp#472). At 4:3 it was never joined, its spanned and uncut tiles drawn as they are.
    // Its tiles are not cut (cut_past_edges) either: mp_hud_uncut_end has sized them already, each held where the game
    // last set it while the game moves it a texel (steady_sizes), and the cut, made to the last texel its rectangles
    // reached in that frame, undid that. As Vine With Me zooms in on its winner, zoomed 1.55 times in a 2048 by 1080
    // window, the last texel its jungle's strips reached went a texel on and back every frame as the game stepped them
    // a little under a pixel, so a strip 150 texels wide was cut to 149 in one frame and left whole in the next, and
    // RT64, which tells a texture by its texels out to the tile's edges, took each for a new texture: dozens of strips,
    // the canopy among them, stood where the next frame has them in each frame between for the zoom's first
    // second or so, ahead of the 3D and the rest of the picture (#472 again). At 4:3 none was cut and none jumped.
    bool uncut_inside = zoomed_uncut;
    zoomed_uncut = false;
    bool turned = (start != 0) && (start == rescaled_span) && rescaled_turned;
    rescaled_span = 0;
    rescaled_turned = false;
    if (!uncut_inside) {
        join_own_picture(rdram, gfx, start, false, turned);
    }
    float scene = scene_zoom();
    zoom_to_sides(rdram, gfx, start, (scene > 0.0f) ? scene : (picture_aspect() * 0.75f),
                  (scene > 0.0f) ? scene_pattern : 0, !uncut_inside);
}

// recomp_hud_backdrop_zoom(gfx, start), a native the patches call, the address of the display list's pointer in a0 and
// where the picture starts in it in a1: see the header.
extern "C" void recomp_hud_backdrop_zoom(uint8_t* rdram, recomp_context* ctx) {
    gpr gfx = ctx->r4;
    gpr start = ctx->r5;
    if ((gfx == 0) || (start == 0)) {
        return;
    }
    join_own_picture(rdram, gfx, start, false);
    zoom_to_sides(rdram, gfx, start, picture_aspect() * 0.75f);
}

extern "C" void mp_hud_front_picture_start(uint8_t* rdram, gpr gfx) {
    front_start = (front_pictures && !picture_4x3) ? (gpr)(int32_t)MEM_W(0, gfx) : 0;
}

extern "C" void mp_hud_front_picture_end(uint8_t* rdram, gpr gfx) {
    gpr start = front_start;
    front_start = 0;
    if (start == 0) {
        return;
    }
    GfxCommand prefix[2];
    gEXEnable(&prefix[0]);
    gEXSetRectAspect(&prefix[1], G_EX_ASPECT_ADJUST);
    GfxCommand suffix[2];
    gEXEnable(&suffix[0]);
    gEXSetRectAspect(&suffix[1], G_EX_ASPECT_AUTO);
    carry_sides(rdram, gfx, start, prefix, 2, suffix, 2);
}

namespace {
    // The box mp_hud_side_span_start started (see the header): the display list's pointer it is drawn through, where
    // its rectangle alignment is in it (its offset set at the end, once the box's extent is known), and the side of
    // the window it goes to (-1 left, 1 right); 0 for none.
    gpr side_span_gfx = 0;
    gpr side_span_align = 0;
    int32_t side_span_side = 0;
    // The most commands of a box mp_hud_side_span_end looks at.
    constexpr int SIDE_SPAN_COMMANDS = 4096;
}

extern "C" void mp_hud_side_span_start(uint8_t* rdram, gpr gfx, int32_t side) {
    side_span_gfx = 0;
    // Only where the scene around it reaches the window's sides, as mp_hud_zoomed_picture_start zooms one: with a 4:3
    // picture's sides black, the box would sit on the black.
    bool zoomed = (scene_zoom() > 0.0f) || (picture_4x3 && (picture_sides == SIDES_FILLED));
    if ((gfx == 0) || (side == 0) || !zoomed || (picture_aspect() <= 4.0f / 3.0f + 0.001f)) {
        return;
    }
    GfxCommand commands[6];
    gEXEnable(&commands[0]);
    gEXSetRectAlign(&commands[1], G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, 0, 0, 0, 0);
    scissor_to_window(&commands[3]);
    side_span_align = (int32_t)MEM_W(0, gfx) + 8;
    emit(rdram, gfx, commands, 6);
    side_span_gfx = gfx;
    side_span_side = side;
}

extern "C" void mp_hud_side_span_end(uint8_t* rdram, gpr gfx) {
    if ((side_span_gfx == 0) || (side_span_gfx != gfx)) {
        side_span_gfx = 0;
        return;
    }
    side_span_gfx = 0;
    const gpr start = side_span_align + 40;
    const gpr end = (int32_t)MEM_W(0, gfx);
    // The box's extent (quarter pixels) from its texture and fill rectangles, and the last scissor it set.
    int32_t left = INT32_MAX, right = INT32_MIN;
    Command scissor{};
    for (gpr at = start; (at < end) && ((at - start) / 8 < SIDE_SPAN_COMMANDS); at += 8) {
        uint32_t w0 = (uint32_t)MEM_W(0, at), w1 = (uint32_t)MEM_W(4, at);
        uint32_t op = w0 >> 24;
        if ((op == 0xE4) || (op == 0xF6)) {
            int32_t ulx = (int32_t)((w1 >> 12) & 0xFFF), lrx = (int32_t)((w0 >> 12) & 0xFFF);
            if (lrx > ulx) {
                left = std::min(left, ulx);
                right = std::max(right, lrx);
            }
            if (op == 0xE4) {
                at += 16;
            }
        } else if (op == G_SETSCISSOR) {
            scissor = {w0, w1};
        }
    }
    // A rectangle drawn at x is at the origin plus x plus the offset: from the window's left edge, or its right less
    // the screen's width; in a picture that stops short of the window's edges, from the window's centre, as a
    // panel's is (mp_hud_sprite_start). The box is moved on from there to as far in from that side as it is from 4:3's
    // nearer edge.
    GfxCommand align[2];
    gEXSetRectAlign(&align[0], G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, 0, 0, 0, 0);
    if (left < right) {
        const int32_t wide = SCREEN_W * 4;
        const int32_t inset = std::max(0, std::min(left, wide - right));
        const float fraction = (side_span_side < 0) ? 0.0f : 1.0f;
        uint16_t origin = (side_span_side < 0) ? G_EX_ORIGIN_LEFT : G_EX_ORIGIN_RIGHT;
        int32_t offset = (side_span_side < 0) ? 0 : -wide;
        float half = picture_short_half();
        if (half > 0.0f) {
            origin = G_EX_ORIGIN_CENTER;
            offset = (int32_t)std::lround(((fraction - 0.5f) * 2.0f * half - fraction * SCREEN_W) * 4.0f);
        }
        offset += (side_span_side < 0) ? (inset - left) : (wide - inset - right);
        gEXSetRectAlign(&align[0], origin, origin, offset, 0, offset, 0);
    }
    for (int i = 0; i < 2; i++) {
        MEM_W(i * 8, side_span_align) = (int32_t)align[i].values.word0;
        MEM_W(i * 8 + 4, side_span_align) = (int32_t)align[i].values.word1;
    }
    // Back to RT64's own alignment, and the game's last scissor set again under it, as the game left it (one it set
    // before the box keeps its own place).
    GfxCommand commands[6];
    gEXSetRectAlign(&commands[0], G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, 0, 0, 0, 0);
    scissor_own(&commands[2]);
    commands[5].values.word0 = scissor.w0;
    commands[5].values.word1 = scissor.w1;
    emit(rdram, gfx, commands, (scissor.w0 != 0) ? 6 : 5);
}

namespace {
    // Where the picture mp_hud_picture_start started is in the display list, after its aspect: 0 for none.
    gpr own_start = 0;
    // Whether the picture mp_hud_picture_start started is zoomed with a scene zoomed whole (recomp_hud_scene_zoom), as
    // mp_hud_zoomed_picture_end zooms one: Mario Party 2's Speed Hockey draws its rink, the ice and its lines, as one
    // picture in its own code (func_8007A7FC_7B3FC), and a backdrop's stretch (below) drew its lines as far apart as the
    // window is wide, past the scene's widest, and its centre circle a wide ellipse in a 32:9 window.
    bool own_zoomed = false;

    // Whether the texture rectangles from start to end reach together from the screen's left edge to its right.
    bool spans_screen(uint8_t* rdram, gpr start, gpr end) {
        int left = SCREEN_W * 4, right = 0;
        for (gpr at = start; (start != 0) && (at < end) && ((at - start) / 8 < SPRITE_COMMANDS); at += 8) {
            uint32_t w0 = (uint32_t)MEM_W(0, at);
            if ((w0 >> 24) == 0xE4) {
                left = std::min(left, (int)(((uint32_t)MEM_W(4, at) >> 12) & 0xFFF));
                right = std::max(right, (int)((w0 >> 12) & 0xFFF));
            }
        }
        return (left <= 0) && (right >= SCREEN_W * 4);
    }
}

extern "C" void mp_hud_picture_start(uint8_t* rdram, gpr gfx) {
    own_zoomed = scene_zoom() > 0.0f;
    own_picture = picture_4x3 && !own_zoomed;
    if (own_picture) {
        GfxCommand commands[2];
        gEXEnable(&commands[0]);
        gEXSetRectAspect(&commands[1], G_EX_ASPECT_ADJUST);
        emit(rdram, gfx, commands, 2);
    }
    own_start = (int32_t)MEM_W(0, gfx);
}

extern "C" void mp_hud_picture_end(uint8_t* rdram, gpr gfx) {
    // Joined, and unpaired from the frame before where its strips lie otherwise against each other, as a sprite's
    // picture behind the scene is, by its first texture image. One zoomed with the scene is joined as a zoomed sprite
    // is, not laid: a laid picture growing or shrinking has each strip the game cut at x 0 drawn uncut as RT64's
    // extended rectangle (uncut_left), which zoom_to_sides didn't read then, and with every strip of it so, it zoomed none
    // and the picture was stretched as a backdrop is (below) for the frames it grew: Mario Party 2's Balloon Burst's platforms
    // and pumps flipped to their 4:3 picture stretched over the window, the scene's 3D off them, as it started and for
    // a few frames mid-game (n64hub/mario-party-2-recomp#317).
    gpr start = own_start;
    own_start = 0;
    join_own_picture(rdram, gfx, start, !own_zoomed);
    if (own_zoomed) {
        own_zoomed = false;
        if (zoom_to_sides(rdram, gfx, start, scene_zoom(), scene_pattern)) {
            return;
        }
    }
    // In a picture wider than 4:3, a backdrop (the picture's rectangles reaching across the screen) goes on to the
    // screen's bottom and sides where it stops a few lines or pixels short of them, as a sprite's does, and is
    // stretched over the window: its commands are moved two on for the aspect before them, and RT64's own is put back
    // after them. Nothing is added for any other picture, so the game's display list grows only by a backdrop's four.
    // RT64 by itself stretches only a rectangle reaching the pass's scissor's right edge: Mario Party 2's Honeycomb
    // Havoc draws its sky, tree and ground (func_8007A7FC_7B3FC) from x 0 to 319, and they stayed in the 4:3 middle,
    // black beside them, and 2.5 lines short of the screen's bottom, a black band under them.
    if (!own_picture && (start != 0)) {
        gpr end = (int32_t)MEM_W(0, gfx);
        picture_to_bottom(rdram, start, end);
        picture_to_sides(rdram, start, end);
        if (spans_screen(rdram, start, end)) {
            for (gpr at = end - 8; at >= start; at -= 8) {
                MEM_W(16, at) = MEM_W(0, at);
                MEM_W(20, at) = MEM_W(4, at);
            }
            GfxCommand commands[4];
            gEXEnable(&commands[0]);
            gEXSetRectAspect(&commands[1], G_EX_ASPECT_STRETCH);
            gEXEnable(&commands[2]);
            gEXSetRectAspect(&commands[3], G_EX_ASPECT_AUTO);
            MEM_W(0, gfx) = (int32_t)start;
            emit(rdram, gfx, commands, 2);
            MEM_W(0, gfx) = (int32_t)(end + 16);
            emit(rdram, gfx, &commands[2], 2);
        }
        return;
    }
    if (own_picture) {
        own_picture = false;
        GfxCommand commands[2];
        gEXEnable(&commands[0]);
        gEXSetRectAspect(&commands[1], G_EX_ASPECT_AUTO);
        emit(rdram, gfx, commands, 2);
    }
}

namespace {
    // The viewport mp_hud_view_picture_start moved (its four floats' address, 0 for none), its words as they were, how
    // far each was moved (left, top, right and bottom), and where the scissor the picture's code writes from it is.
    gpr view_moved = 0;
    uint32_t view_words[4] = {};
    int32_t view_moves[4] = {};
    gpr view_scissor = 0;
    // Where the picture's strips start in the display list, after the scissor its code writes, for join_strips at
    // mp_hud_view_picture_end: 0 for none.
    gpr view_strips = 0;
    // Whether mp_hud_wide_strips_picture_start or mp_hud_view_picture_start set the rectangles' aspect, for
    // mp_hud_view_picture_end to put back.
    bool strips_wide = false;
    // Whether mp_hud_wide_strips_picture_start's picture is stretched over the window (a picture wider than 4:3), for
    // mp_hud_view_picture_end to carry its strips on to the screen's side (picture_to_sides).
    bool strips_stretched = false;
    // Whether mp_hud_wide_strips_picture_start's picture is in a scene zoomed whole (recomp_hud_scene_zoom), for
    // mp_hud_view_picture_end to zoom its strips with the scene (zoom_to_sides).
    bool strips_zoomed = false;
    // Whether the picture is mp_hud_view_picture_start's, a backdrop drawn opaque, whose strips and joins
    // mp_hud_view_picture_end overlaps (join_strips): a picture mp_hud_strips_picture_start started may be drawn in
    // front of the scene (Grab Bag's ring), where one drawn over another could show through it. (A sprite behind the
    // scene is overlapped by what its texels and combiner say: see the header.)
    bool view_backdrop = false;
    // Whether the next picture mp_hud_view_picture_start starts is tiled to the window's sides
    // (mp_hud_view_picture_tiled), whether the one it started is, its width and how far back its rectangles are aligned
    // (quarter pixels), for tile_to_sides.
    bool view_tile_next = false;
    bool view_tiled = false;
    float view_tile_width = 0.0f;
    int32_t view_tile_dx = 0;
    int32_t view_tile_dy = 0;
}

// The next picture mp_hud_view_picture_start starts, in a picture wider than 4:3, is repeated out to the window's sides
// at its own size (see the header).
extern "C" void mp_hud_view_picture_tiled(uint8_t* rdram) {
    view_tile_next = true;
}

extern "C" void mp_hud_view_picture_start(uint8_t* rdram, gpr gfx, gpr viewport, float left, float top, float right,
                                          float bottom, int32_t scissor) {
    view_moved = 0;
    strips_key = 0;
    view_backdrop = true;
    view_tiled = view_tile_next && !picture_4x3;
    view_tile_next = false;
    view_tile_width = (right - left) * 4;
    view_tile_dx = 0;
    view_tile_dy = 0;
    // In a scene zoomed whole (recomp_hud_scene_zoom), the picture is zoomed with it at mp_hud_view_picture_end
    // (zoom_to_sides), not moved or tiled: what showed past 4:3 is outside the zoomed window. Left as RT64 draws it, a
    // picture that grows past the screen was stretched over the window: Winner's Wheel's star behind the wheel, a
    // ring a 32:9 window drew three times as wide as it is high.
    if (scene_zoom() > 0.0f) {
        view_tiled = false;
        strips_zoomed = true;
        view_strips = (int32_t)MEM_W(0, gfx) + scissor + 8;
        return;
    }
    // In a 4:3 picture, the picture is kept 4:3 whether it is moved or not. RT64 stretches a rectangle that covers its
    // scissor's whole width over the window (its aspect AUTO), and a picture that fits the screen exactly covers it
    // with each strip: Bobbing Bow-loons' brick wall, its viewport moved as the opening zooms out over it, was drawn
    // 4:3 till the zoom stopped with it the screen's size, then a window's width over 4:3's wider in one frame, cut
    // back to the 4:3 middle (its bricks 1.4 times as wide in a 1.9:1 window, their rows as high), and narrowed again
    // as the closing zoomed in. A tiled one keeps its own shape too, its copies beside it.
    if (picture_4x3 || view_tiled) {
        GfxCommand commands[2];
        gEXEnable(&commands[0]);
        gEXSetRectAspect(&commands[1], G_EX_ASPECT_ADJUST);
        emit(rdram, gfx, commands, 2);
        strips_wide = true;
    }
    view_strips = (int32_t)MEM_W(0, gfx) + scissor + 8;
    int32_t moved_right = (int32_t)std::ceil(std::fmax(0.0f, -left));
    int32_t moved_down = (int32_t)std::ceil(std::fmax(0.0f, -top));
    if ((moved_right == 0) && (moved_down == 0)) {
        return;
    }
    uint32_t words[4];
    for (int i = 0; i < 4; i++) {
        words[i] = (uint32_t)MEM_W(i * 4, viewport);
    }
    // The viewport's top stays and its bottom goes twice as far down, its middle (where the picture is put) as far as
    // the picture: the strips the function leaves out above the viewport's top and below its bottom are then those
    // wholly above the screen and as many lines below it, not those above the moved top, and a strip is left out a
    // frame after it is gone from the screen. Left out while a line of it still showed in a frame between the game's
    // now and then: Bounce 'n' Trounce's canopy, as it grew, lost its top strip in a game frame where the strip went
    // wholly above the moved top, and the strip under it, paired with its own place in the frame before, slid up from
    // there over the frames between, black above it, a bar along the window's top edge flickering as it grew.
    int32_t moves[4] = {moved_right, 0, moved_right, 2 * moved_down};
    // A rectangle's corner and a scissor's are 12 bits of quarter pixels: one moved past 1023 would wrap.
    float far_right = std::fmax(right, word_float(words[2])) + moved_right;
    float far_bottom = std::fmax(bottom + moved_down, word_float(words[3]) + moves[3]);
    if ((word_float(words[0]) < 0.0f) || (word_float(words[1]) < 0.0f) || (far_right > 1023.0f) ||
        (far_bottom > 1023.0f)) {
        return;
    }
    for (int i = 0; i < 4; i++) {
        view_words[i] = words[i];
        view_moves[i] = moves[i];
        MEM_W(i * 4, viewport) = (int32_t)float_word(word_float(words[i]) + (float)moves[i]);
    }
    view_moved = viewport;
    view_tile_dx = moved_right * 4;
    view_tile_dy = moved_down * 4;
    GfxCommand commands[3];
    gEXEnable(&commands[0]);
    gEXSetRectAlign(&commands[1], G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, -moved_right * 4, -moved_down * 4,
                    -moved_right * 4, -moved_down * 4);
    emit(rdram, gfx, commands, 3);
    view_scissor = (int32_t)MEM_W(0, gfx) + scissor;
    view_strips = view_scissor + 8;
}

extern "C" void mp_hud_strips_picture_start(uint8_t* rdram, gpr gfx, uint32_t key) {
    view_moved = 0;
    strips_key = (gpr)(int32_t)key;
    view_backdrop = false;
    view_strips = (int32_t)MEM_W(0, gfx);
}

// mp_hud_wide_strips_picture_start: mp_hud_strips_picture_start for a picture that fills the screen, stretched over
// the window in a picture wider than 4:3 (kept to 4:3 in a 4:3 one) until mp_hud_view_picture_end. RT64 by itself
// stretches only a rectangle reaching the pass's scissor's right edge, and Mario Party 2's Bowl Over draws its
// backdrop, 320 by 240, in rectangles ending at x 318 under a scissor to 319 (func_80105EE4_140274_BowlOver): with its
// views widened, it stayed in the 4:3 middle, black beside it. Stretched, mp_hud_view_picture_end has its strips and
// the scissor go on to the screen's right edge (picture_to_sides, scissor_to_side), or the column short of it is a
// black line down the window's edge, and puts the game's scissor back after them.
extern "C" void mp_hud_wide_strips_picture_start(uint8_t* rdram, gpr gfx, uint32_t key) {
    if (scene_zoom() > 0.0f) {
        mp_hud_strips_picture_start(rdram, gfx, key);
        strips_zoomed = true;
        return;
    }
    GfxCommand commands[2];
    gEXEnable(&commands[0]);
    gEXSetRectAspect(&commands[1], picture_4x3 ? G_EX_ASPECT_ADJUST : G_EX_ASPECT_STRETCH);
    emit(rdram, gfx, commands, 2);
    mp_hud_strips_picture_start(rdram, gfx, key);
    strips_wide = true;
    strips_stretched = !picture_4x3;
}

extern "C" void mp_hud_view_picture_end(uint8_t* rdram, gpr gfx) {
    join_strips(rdram, gfx, view_strips, strips_key, true, false, view_backdrop);
    if (strips_zoomed) {
        strips_zoomed = false;
        zoom_to_sides(rdram, gfx, view_strips, scene_zoom(), scene_pattern);
    }
    if (strips_stretched) {
        strips_stretched = false;
        gpr end = (int32_t)MEM_W(0, gfx);
        picture_to_sides(rdram, view_strips, end);
        uint32_t put_back[2];
        if (scissor_to_side(rdram, view_strips, end, put_back)) {
            GfxCommand scissor;
            scissor.values.word0 = put_back[0];
            scissor.values.word1 = put_back[1];
            emit(rdram, gfx, &scissor, 1);
        }
    }
    if (view_tiled && (view_strips != 0)) {
        // From the top to the bottom of the scissor the picture's code wrote just before its strips (its bottom as far
        // up as the viewport was moved down), or the screen's.
        uint32_t word0 = (uint32_t)MEM_W(-8, view_strips);
        uint32_t word1 = (uint32_t)MEM_W(-4, view_strips);
        bool scissor = (word0 >> 24) == 0xED;
        int32_t top = scissor ? (int32_t)(word0 & 0xFFF) : 0;
        int32_t bottom = scissor ? (int32_t)(word1 & 0xFFF) - ((view_moved != 0) ? 4 * view_moves[3] : 0) : SCREEN_H * 4;
        tile_to_sides(rdram, gfx, view_strips, view_tile_width, view_tile_dx, view_tile_dy, top, bottom);
    }
    view_tiled = false;
    view_backdrop = false;
    view_strips = 0;
    strips_key = 0;
    if (strips_wide) {
        strips_wide = false;
        GfxCommand commands[2];
        gEXEnable(&commands[0]);
        gEXSetRectAspect(&commands[1], G_EX_ASPECT_AUTO);
        emit(rdram, gfx, commands, 2);
    }
    if (view_moved == 0) {
        return;
    }
    for (int i = 0; i < 4; i++) {
        MEM_W(i * 4, view_moved) = (int32_t)view_words[i];
    }
    view_moved = 0;
    // The scissor the picture's code wrote from the moved viewport (gDPSetScissor: x and y of each corner, 12 bits of
    // quarter pixels each), back where the viewport is: gEXSetRectAlign moves rectangles, not scissors.
    uint32_t word0 = (uint32_t)MEM_W(0, view_scissor);
    uint32_t word1 = (uint32_t)MEM_W(4, view_scissor);
    if ((word0 >> 24) == 0xED) {
        uint32_t left = 4 * (uint32_t)view_moves[0];
        uint32_t top = 4 * (uint32_t)view_moves[1];
        uint32_t right = 4 * (uint32_t)view_moves[2];
        uint32_t bottom = 4 * (uint32_t)view_moves[3];
        word0 = (word0 & 0xFF000000u) | ((((word0 >> 12) & 0xFFF) - left) << 12) | ((word0 & 0xFFF) - top);
        word1 = (word1 & 0xFF000000u) | ((((word1 >> 12) & 0xFFF) - right) << 12) | ((word1 & 0xFFF) - bottom);
        MEM_W(0, view_scissor) = (int32_t)word0;
        MEM_W(4, view_scissor) = (int32_t)word1;
    }
    view_scissor = 0;
    GfxCommand commands[3];
    gEXEnable(&commands[0]);
    gEXSetRectAlign(&commands[1], G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, 0, 0, 0, 0);
    emit(rdram, gfx, commands, 3);
}

namespace {
    // The address of the list's pointer mp_hud_list_picture_start was given.
    gpr list_picture = 0;
}

extern "C" void mp_hud_list_picture_start(uint8_t* rdram, gpr list) {
    list_picture = list;
}

extern "C" void mp_hud_list_picture_end(uint8_t* rdram, gpr end, uint32_t size) {
    if (list_picture == 0) {
        return;
    }
    gpr start = (int32_t)MEM_W(0, list_picture);
    list_picture = 0;
    constexpr int32_t command = 8;
    // The list's commands, the two of the aspect at its start, AUTO and the gSPEndDisplayList.
    if ((end < start) || ((uint32_t)(end - start) + 4 * command > size)) {
        return;
    }
    int32_t end_word0 = MEM_W(0, end);
    int32_t end_word1 = MEM_W(4, end);
    for (gpr at = end; at > start;) {
        at -= command;
        MEM_W(2 * command, at) = MEM_W(0, at);
        MEM_W(2 * command + 4, at) = MEM_W(4, at);
    }
    GfxCommand commands[3];
    gEXEnable(&commands[0]);
    gEXSetRectAspect(&commands[1], picture_4x3 ? G_EX_ASPECT_ADJUST : G_EX_ASPECT_STRETCH);
    gEXSetRectAspect(&commands[2], G_EX_ASPECT_AUTO);
    for (int i = 0; i < 2; i++) {
        MEM_W(i * command, start) = commands[i].values.word0;
        MEM_W(i * command + 4, start) = commands[i].values.word1;
    }
    gpr moved_end = end + 2 * command;
    MEM_W(0, moved_end) = commands[2].values.word0;
    MEM_W(4, moved_end) = commands[2].values.word1;
    MEM_W(command, moved_end) = end_word0;
    MEM_W(command + 4, moved_end) = end_word1;
}

namespace {
    // The frame's display list a sprite is drawn into, from mp_hud_sprite_list: its start, its size in bytes and the
    // game's frame number. 0 for none told.
    gpr frame_list = 0;
    int32_t frame_list_bytes = 0;
    int32_t frame_list_frame = 0;
    // The vertices join_triangle_strips put at the top of frame_list this frame, in bytes.
    int32_t strip_vertex_bytes = 0;
    gpr strip_vertex_list = 0;
    int32_t strip_vertex_frame = 0;

    // Room for bytes of vertices at the top of the frame's display list, below those already put there this frame,
    // with head the list's next command: 0 where the list isn't known, head isn't in it, or the vertices would take
    // more than an eighth of the list or leave less than a quarter of it between head and them. The game draws its
    // frame in no more than half the list (patches/display_lists.c doubles it), and the engine's tags stop a quarter
    // short of its end (src/model_ids.cpp), so neither reaches them.
    gpr strip_vertex_room(int32_t bytes, gpr head) {
        if ((frame_list == 0) || (frame_list_bytes <= 0) || (head < frame_list) ||
            (head >= frame_list + (gpr)frame_list_bytes)) {
            return 0;
        }
        if ((strip_vertex_list != frame_list) || (strip_vertex_frame != frame_list_frame)) {
            strip_vertex_list = frame_list;
            strip_vertex_frame = frame_list_frame;
            strip_vertex_bytes = 0;
        }
        int32_t used = strip_vertex_bytes + ((bytes + 15) & ~15);
        gpr at = frame_list + (gpr)(frame_list_bytes - used);
        if ((used > frame_list_bytes / 8) || ((int64_t)at - (int64_t)head < frame_list_bytes / 4)) {
            return 0;
        }
        strip_vertex_bytes = used;
        return at;
    }

    // F3DEX2's G_VTX, G_TRI2 and gSPBranchList's commands, and its vertex's size.
    constexpr uint32_t G_VTX_OP = 0x01;
    constexpr uint32_t G_TRI2_OP = 0x06;
    constexpr int32_t VERTEX_BYTES = 16;
    // The vertices F3DEX2 holds at once.
    constexpr int32_t VERTEX_CACHE = 32;

    // A strip of a sprite drawn in triangles (a G_VTX of four vertices and a G_TRI2 of the two triangles between them):
    // its first and last command, what it is drawn from (texture image, the load tile's and its own tile's settings,
    // its LoadTile and tile size), its corners' vertices (top left, top right, bottom left, bottom right: its top the
    // first row it loaded), the rows it loaded, and its G_TRI2's six vertices as those corners (0 to 3).
    struct TriangleStrip {
        int first, last;
        Command image, load_tile, own_tile, load, size;
        gpr corner[4];
        int32_t from, to;
        int32_t x[4], y[4], z[4], s[4], t[4];
        int role[6];
    };

    bool read_triangle_strip(uint8_t* rdram, TriangleStrip& strip, gpr vertices, const Command& tri) {
        int32_t index[6] = {
            (int32_t)((tri.w0 >> 16) & 0xFF) / 2, (int32_t)((tri.w0 >> 8) & 0xFF) / 2, (int32_t)(tri.w0 & 0xFF) / 2,
            (int32_t)((tri.w1 >> 16) & 0xFF) / 2, (int32_t)((tri.w1 >> 8) & 0xFF) / 2, (int32_t)(tri.w1 & 0xFF) / 2,
        };
        int32_t x[4], y[4], z[4], s[4], t[4];
        for (int i = 0; i < 4; i++) {
            gpr v = vertices + i * VERTEX_BYTES;
            x[i] = (int16_t)MEM_H(0, v);
            y[i] = (int16_t)MEM_H(2, v);
            z[i] = (int16_t)MEM_H(4, v);
            s[i] = (int16_t)MEM_H(8, v);
            t[i] = (int16_t)MEM_H(10, v);
        }
        // Its corners: the two of the lesser t its top, each pair's lesser s its left.
        int order[4] = {0, 1, 2, 3};
        std::sort(order, order + 4, [&](int a, int b) { return (t[a] != t[b]) ? (t[a] < t[b]) : (s[a] < s[b]); });
        int tl = order[0], tr = order[1], bl = order[2], br = order[3];
        if ((t[tl] != t[tr]) || (t[bl] != t[br]) || (t[tl] >= t[bl]) || (s[tl] >= s[tr]) || (s[tl] != s[bl]) ||
            (s[tr] != s[br]) || (x[tl] != x[bl]) || (x[tr] != x[br]) || (y[tl] != y[tr]) || (y[bl] != y[br]) ||
            (z[tl] != z[tr]) || (z[tl] != z[bl]) || (z[tl] != z[br])) {
            return false;
        }
        // Each side's two vertices alike but for their y and t (their colour or normal; F3DEX2 reads no flag, which
        // games leave as whatever was there, as Log Jam's do).
        for (int pair = 0; pair < 2; pair++) {
            gpr a = vertices + (pair == 0 ? tl : tr) * VERTEX_BYTES, b = vertices + (pair == 0 ? bl : br) * VERTEX_BYTES;
            if (MEM_W(12, a) != MEM_W(12, b)) {
                return false;
            }
        }
        int corner_of[4];
        corner_of[tl] = 0;
        corner_of[tr] = 1;
        corner_of[bl] = 2;
        corner_of[br] = 3;
        int from_corner[4] = {tl, tr, bl, br};
        for (int i = 0; i < 6; i++) {
            if (index[i] > 3) {
                return false;
            }
            strip.role[i] = corner_of[index[i]];
        }
        for (int c = 0; c < 4; c++) {
            int i = from_corner[c];
            strip.corner[c] = vertices + i * VERTEX_BYTES;
            strip.x[c] = x[i];
            strip.y[c] = y[i];
            strip.z[c] = z[i];
            strip.s[c] = s[i];
            strip.t[c] = t[i];
        }
        return true;
    }

    // Its rows' height in its vertices' y and t: false where a row isn't a whole number of either.
    bool row_steps(const TriangleStrip& strip, int32_t& dy, int32_t& dt) {
        int32_t rows = strip.to - strip.from + 1;
        int32_t height = strip.y[2] - strip.y[0], texels = strip.t[2] - strip.t[0];
        if ((rows <= 0) || (height % rows != 0) || (texels % rows != 0)) {
            return false;
        }
        dy = height / rows;
        dt = texels / rows;
        return (dy != 0) && (dt != 0);
    }

    // Whether next goes on from strip: the next rows of the same picture, loaded and drawn alike, its top the same
    // vertices as strip's bottom, its rows as tall, and both two rows tall or more.
    bool goes_on(uint8_t* rdram, const TriangleStrip& strip, const TriangleStrip& next) {
        int32_t dy, dt, next_dy, next_dt;
        if (!row_steps(strip, dy, dt) || !row_steps(next, next_dy, next_dt) || (dy != next_dy) || (dt != next_dt) ||
            (next.from != strip.to + 1) || (strip.to - strip.from < 1) || (next.to - next.from < 1) ||
            (columns(strip.load) != columns(next.load)) || (columns(strip.size) != columns(next.size))) {
            return false;
        }
        for (int c = 0; c < 2; c++) {
            if ((next.x[c] != strip.x[c + 2]) || (next.y[c] != strip.y[c + 2]) || (next.z[c] != strip.z[c + 2]) ||
                (next.s[c] != strip.s[c + 2]) || (next.t[c] != strip.t[c + 2]) ||
                (MEM_W(12, next.corner[c]) != MEM_W(12, strip.corner[c]))) {
                return false;
            }
        }
        return true;
    }

    // A sprite drawn in triangles a few rows at a time (Mario Party 3's Log Jam hills and grass, 320 texels of colour
    // indices in strips of 6 rows, each its own load and two triangles) is joined as join_strips joins one of texture
    // rectangles: where a strip goes on from the one above it (goes_on), the one above stops a texel short, the next
    // starts a texel later, and between them the two rows each side of the join are loaded and drawn over those two
    // texels. Its strips' vertices are the game's, shared from one strip to the next, so each strip and join is drawn
    // from vertices of its own put at the top of the frame's display list (strip_vertex_room), and its commands are
    // rewritten in their own place: the image and tile settings once, then each strip's and join's load, tile size
    // and two triangles, the vertices loaded up to F3DEX2's 32 at a time. Left as drawn where any strip isn't one
    // (read_triangle_strip), its strips aren't all drawn from the same picture and tiles, it is drawn through anything
    // else between them, a join wouldn't fit in TMEM's room its strips take, or the list has no room.
    void join_triangle_strips(uint8_t* rdram, gpr gfx, gpr start) {
        gpr end = (int32_t)MEM_W(0, gfx);
        if ((start == 0) || (frame_list == 0) || (end <= start) || ((end - start) / 8 > SPRITE_COMMANDS)) {
            return;
        }
        int count = (end - start) / 8;
        std::vector<Command> commands(count);
        for (int i = 0; i < count; i++) {
            commands[i] = {(uint32_t)MEM_W(i * 8, start), (uint32_t)MEM_W(i * 8 + 4, start)};
        }
        // The run of strips: from the command after the last that isn't a strip's, up to the last G_TRI2.
        std::vector<TriangleStrip> strips;
        Command image{}, tiles[8]{}, load{}, size{};
        gpr vertices = 0;
        int run_first = -1, strip_first = -1;
        for (int i = 0; i < count; i++) {
            const Command& c = commands[i];
            uint32_t op = c.w0 >> 24;
            if (strip_first < 0) {
                strip_first = i;
            }
            if ((op == 0xE6) || (op == 0xE7) || (op == 0xE8)) {
                continue;
            } else if (op == 0xFD) {
                image = c;
            } else if (op == 0xF5) {
                tiles[(c.w1 >> 24) & 7] = c;
            } else if (op == 0xF4) {
                load = c;
            } else if (op == 0xF2) {
                size = c;
            } else if ((op == G_VTX_OP) && (((c.w0 >> 12) & 0xFF) == 4) && (((c.w0 >> 1) & 0x7F) == 4) &&
                       (vertices == 0) && (((c.w1 >> 24) & 0xF) == 0)) {
                // Its vertices at an address of RDRAM's own (segment 0), as F3DEX2 reads it.
                vertices = (gpr)(int32_t)(0x80000000u | (c.w1 & 0x00FFFFFFu));
            } else if ((op == G_TRI2_OP) && (vertices != 0) && (image.w0 != 0) && (load.w0 != 0) && (size.w0 != 0)) {
                TriangleStrip strip{};
                strip.first = strip_first;
                strip.last = i;
                strip.image = image;
                strip.load_tile = tiles[(load.w1 >> 24) & 7];
                strip.own_tile = tiles[(size.w1 >> 24) & 7];
                strip.load = load;
                strip.size = size;
                strip.from = first_row(load);
                strip.to = last_row(load);
                bool whole = (strip.from >= 0) && (strip.to >= strip.from) && (first_row(size) == strip.from) &&
                             (last_row(size) == strip.to) && (((load.w1 >> 24) & 7) != ((size.w1 >> 24) & 7)) &&
                             (strip.load_tile.w0 != 0) && (strip.own_tile.w0 != 0) &&
                             ((strip.own_tile.w1 & MASK_T) == 0);
                if (!whole || !read_triangle_strip(rdram, strip, vertices, c)) {
                    return;
                }
                if (strips.empty()) {
                    run_first = strip_first;
                }
                strips.push_back(strip);
                vertices = 0;
                strip_first = -1;
            } else if (strips.empty()) {
                // Commands before the first strip: what its run starts after.
                image = {};
                load = {};
                size = {};
                vertices = 0;
                strip_first = -1;
            } else {
                break;
            }
        }
        if (strips.size() < 2) {
            return;
        }
        const TriangleStrip& first = strips[0];
        int32_t most_rows = 0;
        for (const TriangleStrip& strip : strips) {
            if (!same(strip.image, first.image) || !same(strip.load_tile, first.load_tile) ||
                !same(strip.own_tile, first.own_tile) || (((strip.load.w1 >> 24) & 7) != ((first.load.w1 >> 24) & 7)) ||
                (((strip.size.w1 >> 24) & 7) != ((first.size.w1 >> 24) & 7))) {
                return;
            }
            most_rows = std::max(most_rows, strip.to - strip.from + 1);
        }
        // A join loads four rows: two each side.
        constexpr int32_t JOIN_ROWS = 4;
        const int n = (int)strips.size();
        std::vector<bool> joined(n, false);
        bool any = false;
        for (int k = 0; k + 1 < n; k++) {
            joined[k] = (most_rows >= JOIN_ROWS) && goes_on(rdram, strips[k], strips[k + 1]);
            any = any || joined[k];
        }
        if (!any) {
            return;
        }
        // The quads drawn, top to bottom: each strip's own rows (less a texel each side it joins), and each join. A
        // quad's top and bottom are edges, each a row of a strip; one going on from the quad above shares its edge.
        struct Edge {
            int strip;
            int32_t row;
        };
        struct Quad {
            int top, bottom, strip;
            Command load, size;
        };
        std::vector<Edge> edges;
        std::vector<Quad> quads;
        auto edge = [&](int strip, int32_t row, bool goes_on_from_last) {
            if (goes_on_from_last && !edges.empty() && (edges.back().row == row)) {
                return (int)edges.size() - 1;
            }
            edges.push_back({strip, row});
            return (int)edges.size() - 1;
        };
        for (int k = 0; k < n; k++) {
            const TriangleStrip& strip = strips[k];
            bool above = (k > 0) && joined[k - 1];
            int32_t top = strip.from + (above ? 1 : 0), bottom = strip.to + 1 - (joined[k] ? 1 : 0);
            if (bottom > top) {
                int t = edge(k, top, above);
                int b = edge(k, bottom, false);
                quads.push_back({t, b, k, strip.load, strip.size});
            }
            if (joined[k]) {
                int t = edge(k, strip.to, true);
                int b = edge(k, strip.to + 2, false);
                quads.push_back({t, b, k, with_rows(strip.load, strip.to - 1, strip.to + 2),
                                 with_rows(strip.size, strip.to - 1, strip.to + 2)});
            }
        }
        // The commands: the image and tiles once, then each quad's load, size and triangles, a G_VTX before the first
        // quad of each run of edges F3DEX2 holds at once.
        std::vector<Command> out;
        out.push_back(first.image);
        out.push_back(first.load_tile);
        out.push_back(first.own_tile);
        gpr room = strip_vertex_room((int32_t)edges.size() * 2 * VERTEX_BYTES, end);
        if (room == 0) {
            return;
        }
        int batch = -1;
        for (const Quad& q : quads) {
            if ((batch < 0) || (q.bottom >= batch + VERTEX_CACHE / 2)) {
                batch = q.top;
                int loaded = std::min((int)edges.size() - batch, VERTEX_CACHE / 2) * 2;
                out.push_back({(G_VTX_OP << 24) | ((uint32_t)loaded << 12) | ((uint32_t)loaded << 1),
                               (uint32_t)(room + batch * 2 * VERTEX_BYTES)});
            }
            out.push_back(q.load);
            out.push_back(q.size);
            // The game's two triangles, their corners this quad's.
            int slot[4] = {(q.top - batch) * 2, (q.top - batch) * 2 + 1, (q.bottom - batch) * 2,
                           (q.bottom - batch) * 2 + 1};
            const int* role = strips[q.strip].role;
            out.push_back({(G_TRI2_OP << 24) | ((uint32_t)slot[role[0]] * 2 << 16) | ((uint32_t)slot[role[1]] * 2 << 8) |
                               ((uint32_t)slot[role[2]] * 2),
                           ((uint32_t)slot[role[3]] * 2 << 16) | ((uint32_t)slot[role[4]] * 2 << 8) |
                               ((uint32_t)slot[role[5]] * 2)});
        }
        int run_last = strips.back().last;
        int run_count = run_last - run_first + 1;
        if ((int)out.size() > run_count) {
            // Given back: the vertices are the last put at the list's top.
            strip_vertex_bytes -= ((int32_t)edges.size() * 2 * VERTEX_BYTES + 15) & ~15;
            return;
        }
        // The vertices: each edge's left and right, copied from its strip's top corners with their y and t its row's.
        for (int e = 0; e < (int)edges.size(); e++) {
            const TriangleStrip& strip = strips[edges[e].strip];
            int32_t dy = 0, dt = 0;
            row_steps(strip, dy, dt);
            int32_t rows = edges[e].row - strip.from;
            for (int side = 0; side < 2; side++) {
                gpr from = strip.corner[side];
                gpr to = room + (e * 2 + side) * VERTEX_BYTES;
                for (int w = 0; w < VERTEX_BYTES; w += 4) {
                    MEM_W(w, to) = MEM_W(w, from);
                }
                MEM_H(2, to) = (int16_t)(strip.y[side] + rows * dy);
                MEM_H(10, to) = (int16_t)(strip.t[side] + rows * dt);
            }
        }
        std::vector<Command> rewritten(commands.begin(), commands.begin() + run_first);
        rewritten.insert(rewritten.end(), out.begin(), out.end());
        rewritten.insert(rewritten.end(), commands.begin() + run_last + 1, commands.end());
        for (int i = 0; i < (int)rewritten.size(); i++) {
            MEM_W(i * 8, start) = (int32_t)rewritten[i].w0;
            MEM_W(i * 8 + 4, start) = (int32_t)rewritten[i].w1;
        }
        MEM_W(0, gfx) = (int32_t)(start + (gpr)rewritten.size() * 8);
    }
}

// mp_hud_sprite_list(list, bytes, frame), from a game's hook as it draws a sprite: the frame's display list the sprite
// is drawn into, its size in bytes and the game's frame number, where join_triangle_strips puts a sprite's vertices.
extern "C" void mp_hud_sprite_list(uint8_t* rdram, gpr list, int32_t bytes, int32_t frame) {
    frame_list = list;
    frame_list_bytes = bytes;
    frame_list_frame = frame;
}

// The end of a reaching sprite: the x mp_hud_sprite_reach moved put back, and its rectangles' alignment with it (two
// commands at commands, for one it moved or a panel's). How many commands it wrote.
static int reach_end(uint8_t* rdram, GfxCommand* commands) {
    bool moved = sprite_reaching && (sprite_moved != 0);
    bool aligned = sprite_aligned;
    sprite_reaching = false;
    sprite_aligned = false;
    sprite_shift = 0.0f;
    if (moved && sprite_moved_float) {
        MEM_W(0, sprite_moved) = (int32_t)sprite_moved_word;
        sprite_moved_float = false;
    } else if (moved) {
        MEM_H(0, sprite_moved) = (int16_t)(MEM_H(0, sprite_moved) - sprite_reach);
    }
    sprite_moved = 0;
    if (!moved && !aligned) {
        return 0;
    }
    gEXSetRectAlign(commands, G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, 0, 0, 0, 0);
    return 2;
}

extern "C" void mp_hud_sprite_end(uint8_t* rdram, gpr gfx) {
    if (sprite_zoom > 0.0f) {
        put_back_fields(rdram);
        // Joined first, as every sprite is (see the header): zoom_to_sides zooms the joins with the strips, so they
        // still meet.
        join_strips(rdram, gfx, sprite_body, sprite_drawn);
        join_triangle_strips(rdram, gfx, sprite_body);
        zoom_to_sides(rdram, gfx, sprite_body, sprite_zoom, (sprite_zoom == scene_zoom()) ? scene_pattern : 0, true,
                      {sprite_reach_width, sprite_drawn_height});
        sprite_zoom = 0.0f;
        sprite_open_gfx = 0;
        sprite_start = 0;
        sprite_body = 0;
        sprite_drawn = 0;
        return;
    }
    // A sprite drawn lower in a scene zoomed in pieces (mp_hud_sprite_piece_float) has its y back as the game had it.
    put_back_fields(rdram);
    sprite_empty = (sprite_open_gfx == gfx) && ((gpr)(int32_t)MEM_W(0, gfx) == sprite_open_end);
    turned_end(rdram, gfx);
    sprite_open_gfx = 0;
    join_strips(rdram, gfx, sprite_body, sprite_drawn, false, sprite_picture);
    join_triangle_strips(rdram, gfx, sprite_body);
    nudge_sprite(rdram, gfx, sprite_body, sprite_drawn);
    sprite_gliding = false;
    if (lower_sprite(rdram, gfx, sprite_body, sprite_drawn)) {
        GfxCommand commands[1];
        gEXForceUpscale2D(&commands[0], 0);
        emit(rdram, gfx, commands, 1);
    }
    if (sprite_unpairing) {
        sprite_unpairing = false;
        own_sprite(rdram, gfx, sprite_body, sprite_drawn);
    }
    // A sprite of a window whose tints moved, in the game frame a cursor leapt in, is unpaired by their flip alone: both
    // flip the same bits.
    if (sprite_leapt) {
        sprite_leapt = false;
        if (!(sprite_step_moved && leap_turned)) {
            unpair_leapt(rdram, sprite_body, (gpr)(int32_t)MEM_W(0, gfx));
        }
    }
    if (sprite_stepped) {
        sprite_stepped = false;
        unpair_stepped(rdram, sprite_body, (gpr)(int32_t)MEM_W(0, gfx));
    }
    if (sprite_panel_key != 0) {
        const uint32_t key = sprite_panel_key;
        sprite_panel_key = 0;
        const gpr end = (gpr)(int32_t)MEM_W(0, gfx);
        if ((sprite_body != 0) && (end > sprite_body) && ((end - sprite_body) / 8 <= MOVED_COMMANDS)) {
            flip_drawn_tiles(rdram, sprite_body, end, key);
        }
    }
    sprite_step_moved = false;
    lift_end(rdram, gfx);
    if (sprite_enlarged) {
        sprite_enlarged = false;
        GfxCommand commands[2];
        gEXEnable(&commands[0]);
        gEXSetRectAspect(&commands[1], G_EX_ASPECT_AUTO);
        close_emit(rdram, gfx, commands, 2);
    }
    gpr drawn_from = sprite_start;
    const bool drawn_nudged = nudges.find(sprite_drawn) != nudges.end();
    sprite_start = 0;
    sprite_body = 0;
    sprite_drawn = 0;
    sprite_reach_pending = false;
    sprite_boxed = false;
    if (sprite_bar) {
        sprite_bar = false;
        if (bar_moved != 0) {
            if (bar_float) {
                MEM_W(FLOAT_SPRITE_X, bar_moved) = bar_x;
                MEM_W(FLOAT_SPRITE_SCALE_X, bar_moved) = bar_scale;
            } else {
                MEM_H(SPRITE_X, bar_moved) = (int16_t)bar_x;
                MEM_W(SPRITE_SCALE_X, bar_moved) = bar_scale;
            }
            bar_moved = 0;
        }
        GfxCommand commands[6];
        gEXEnable(&commands[0]);
        gEXSetRectAspect(&commands[1], G_EX_ASPECT_AUTO);
        scissor_own(&commands[2]);
        whole_screen(&commands[5]);
        close_emit(rdram, gfx, commands, 6);
        return;
    }
    if (sprite_clipped) {
        sprite_clipped = false;
        GfxCommand commands[7];
        int count = 0;
        gEXEnable(&commands[count++]);
        count += reach_end(rdram, &commands[count]);
        scissor_own(&commands[count]);
        count += 3;
        whole_screen(&commands[count++]);
        close_emit(rdram, gfx, commands, count);
        return;
    }
    if (sprite_picture) {
        sprite_picture = false;
        if (picture_widened != 0) {
            MEM_H(SPRITE_X, picture_widened) = picture_x;
            MEM_H(SPRITE_BOX_LEFT, picture_widened) = picture_box_left;
            MEM_H(SPRITE_BOX_RIGHT, picture_widened) = picture_box_right;
            picture_widened = 0;
        }
        // Where the game drew a window's tint, to cut the window's other sprites to.
        if (picture_tint != 0) {
            for (Window& window : windows) {
                for (Tint& tint : window.tints) {
                    if ((window.group != 0) && (tint.sprite == picture_tint)) {
                        const float left = tint.left, right = tint.right;
                        drawn_across(rdram, drawn_from, (gpr)(int32_t)MEM_W(0, gfx), tint.left, tint.right);
                        tint.moved = (tint.left != left) || (tint.right != right);
                    }
                }
            }
            unpair_tint(rdram, drawn_from, (gpr)(int32_t)MEM_W(0, gfx), picture_tint);
            picture_tint = 0;
        } else {
            picture_to_bottom(rdram, drawn_from, (gpr)(int32_t)MEM_W(0, gfx));
            if (!drawn_nudged) {
                picture_to_sides(rdram, drawn_from, (gpr)(int32_t)MEM_W(0, gfx));
            }
        }
        if (sprite_front) {
            sprite_front = false;
            if (!sprite_empty) {
                carry_sides(rdram, gfx, drawn_from);
            }
        }
        if (sprite_sides) {
            sprite_sides = false;
            if (!sprite_empty) {
                carry_sides(rdram, gfx, drawn_from);
            }
        }
        GfxCommand commands[2];
        gEXEnable(&commands[0]);
        gEXSetRectAspect(&commands[1], G_EX_ASPECT_AUTO);
        close_emit(rdram, gfx, commands, 2);
        return;
    }
    if (sprite_reaching) {
        GfxCommand commands[7];
        int count = 0;
        gEXEnable(&commands[count++]);
        count += reach_end(rdram, &commands[count]);
        scissor_own(&commands[count]);
        count += 3;
        whole_screen(&commands[count++]);
        close_emit(rdram, gfx, commands, count);
        return;
    }
    if (!sprite_aligned) {
        return;
    }
    sprite_aligned = false;
    sprite_shift = 0.0f;

    GfxCommand commands[7];
    gEXEnable(&commands[0]);
    gEXSetRectAlign(&commands[1], G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, 0, 0, 0, 0);
    scissor_own(&commands[3]);
    whole_screen(&commands[6]);
    close_emit(rdram, gfx, commands, 7);
}

namespace {
    // A scene drawn by a game's own function at a scale (mp_hud_rescaled_start and mp_hud_rescaled_end): where its
    // commands start, the scale it was last drawn at, and whether its tiles are unpaired (unpair_tile), 0 or 1.
    struct Rescaled {
        gpr start;
        uint32_t scale;
        uint32_t mirror;
        bool seen;
    };

    // By the caller's key.
    std::unordered_map<uint32_t, Rescaled> rescaled;

    // The most commands of a scene mp_hud_rescaled_end looks at.
    constexpr int RESCALED_COMMANDS = 16384;
}

extern "C" void mp_hud_rescaled_start(uint8_t* rdram, gpr gfx, uint32_t key) {
    rescaled[key].start = (int32_t)MEM_W(0, gfx);
}

extern "C" void mp_hud_rescaled_end(uint8_t* rdram, gpr gfx, uint32_t key, uint32_t scale) {
    auto found = rescaled.find(key);
    if (found == rescaled.end()) {
        return;
    }
    Rescaled& scene = found->second;
    gpr start = scene.start;
    gpr end = (int32_t)MEM_W(0, gfx);
    scene.start = 0;
    rescaled_span = start;
    rescaled_turned = false;
    if (!scene.seen) {
        scene.seen = true;
        scene.scale = scale;
        return;
    }
    bool spanned = (start != 0) && (end > start) && ((end - start) / 8 <= RESCALED_COMMANDS);
    if (scene.scale != scale) {
        scene.scale = scale;
        scene.mirror ^= 1;
        rescaled_turned = spanned;
    }
    if ((scene.mirror == 0) || !spanned) {
        return;
    }
    int count = (int)((end - start) / 8);
    // The tiles the span's texture rectangles are drawn with (gSPTextureRectangle and its flipped kin).
    uint32_t drawn = 0;
    for (int i = 0; i < count; i++) {
        uint32_t op = (uint32_t)MEM_W(i * 8, start) >> 24;
        if ((op == 0xE4) || (op == 0xE5)) {
            drawn |= 1u << (((uint32_t)MEM_W(i * 8 + 4, start) >> 24) & 7);
        }
    }
    for (int i = 0; i < count; i++) {
        if (((uint32_t)MEM_W(i * 8, start) >> 24) != 0xF5) {
            continue;
        }
        uint32_t w1 = (uint32_t)MEM_W(i * 8 + 4, start);
        if ((drawn & (1u << ((w1 >> 24) & 7))) == 0) {
            continue;
        }
        unpair_tile(w1);
        MEM_W(i * 8 + 4, start) = (int32_t)w1;
    }
}

namespace {
    // A texture rectangle of a scene the game cuts at the screen's left and top edges, as a game frame drew it: the
    // texture it was drawn from (the last gDPSetTextureImage before it) and its tile, the texels at its lower right
    // (10.5), which a cut at its upper left leaves as they were, its lower right (quarter pixels), the texels it
    // begins at uncut, and whether it was drawn in a split screen's lower piece.
    struct UncutRect {
        uint32_t image;
        uint32_t tile;
        int32_t end_s, end_t;
        int32_t lrx, lry;
        int32_t s0, t0;
        bool lower;
    };

    // A scene (mp_hud_uncut_start and mp_hud_uncut_end): where its commands start, and its rectangles in the last
    // game frame whose call drew any.
    struct Uncut {
        gpr start;
        std::vector<UncutRect> before;
        // The first row (quarter pixels) of a split screen's lower piece, 0 for a scene not split (mp_hud_uncut_split).
        int32_t lower = 0;
    };

    // The farthest column and row (10.2) the game set a tile size (gDPSetTileSize) to just after loading its texels
    // (gDPLoadTile), and the call of mp_hud_uncut_end that drew (uncut_calls) it was last set in.
    struct UncutSize {
        uint32_t lrs;
        uint32_t lrt;
        uint32_t seen;
    };

    // By the texture the texels were loaded from, the tile, and its upper left corner (uls, ult), in any scene.
    std::map<std::array<uint32_t, 4>, UncutSize> uncut_sizes;

    // The calls of mp_hud_uncut_end that drew.
    uint32_t uncut_calls = 0;

    // A tile size not set in so many calls that drew is forgotten: some 2 seconds of a game drawing two such scenes at
    // 30 frames a second.
    constexpr uint32_t UNCUT_SIZE_CALLS = 120;

    // A texel's column or row in a tile size's coordinates (10.2).
    constexpr uint32_t SIZE_TEXEL = 4;

    // By the caller's key.
    std::unordered_map<uint32_t, Uncut> uncut;

    // The most commands of a scene mp_hud_uncut_end looks at.
    constexpr int UNCUT_COMMANDS = 16384;

    // A rectangle's step (5.10) as it draws: in copy mode it steps 4 texels a pixel as the game writes it, for 1.
    int32_t uncut_step(int32_t step) {
        return (step == 4 * STEP_ONE) ? STEP_ONE : step;
    }

    // Where a rectangle cut at 0 begins uncut, in quarter pixels (0 or less), from the texel it shows at 0 (cut, 10.5)
    // and the texel it begins at uncut: the game moved its edge to 0 and its texel by as many texels as it cut off
    // (a quarter pixel is step / 128 of the texel's 32nds).
    int32_t uncut_edge(int32_t cut, int32_t begins, int32_t step) {
        return -(int32_t)std::lround((double)(cut - begins) * 128.0 / uncut_step(step));
    }

    // A tile size's right or lower edge (edge, 10.2) as steady_sizes sets it, from the farthest it was set to before
    // (held: the edge it last set, 0 for none) and the farthest the texels loaded reach (loaded), and held as it is.
    uint32_t steady_edge(uint32_t& held, uint32_t edge, uint32_t loaded) {
        if ((held != 0) && (held <= loaded) && ((edge < held) || (edge == held + SIZE_TEXEL))) {
            return held;
        }
        held = edge;
        return edge;
    }

    // The farthest right edge (10.2) of a tile that starts at its load's first column, both given in 10.2 in the texel
    // size they were loaded in (load_uls, load_lrs, load_siz), for a tile of the texel size siz: 4-bit texels are loaded
    // as 8-bit ones, two to each. -1 for a tile starting elsewhere (uls).
    int32_t loaded_edge(uint32_t uls, uint32_t siz, uint32_t load_uls, uint32_t load_lrs, uint32_t load_siz) {
        if (((uls << siz) != (load_uls << load_siz)) || (load_lrs < load_uls)) {
            return -1;
        }
        uint32_t columns = ((((load_lrs - load_uls) / SIZE_TEXEL) + 1) << load_siz) >> siz;
        return (columns > 0) ? (int32_t)(uls + (columns - 1) * SIZE_TEXEL) : -1;
    }

    // Moves the right and lower edges of each tile size of a scene's commands the game set just after loading its
    // texels out to the farthest column and row the game set them to in the last UNCUT_SIZE_CALLS (the same texture,
    // tile and upper left corner, in any scene), as far as the texels loaded reach: columns and rows the game draws
    // those texels with itself. One the game moves a single texel farther than that is held where it was, so a strip it
    // first sizes a texel farther in a frame of the zoom pairs with the frame before's (a texel it then leaves out);
    // farther still is taken as the game's new size. The right edge only where the tile starts at the load's first
    // column, its columns counted in its own texel size (loaded_edge).
    void steady_sizes(uint8_t* rdram, gpr start, int count) {
        uncut_calls++;
        for (auto it = uncut_sizes.begin(); it != uncut_sizes.end();) {
            it = (uncut_calls - it->second.seen > UNCUT_SIZE_CALLS) ? uncut_sizes.erase(it) : std::next(it);
        }
        uint32_t image = 0;
        bool loaded = false;
        uint32_t siz[8] = {};
        uint32_t load_siz = 0, load_uls = 0, load_ult = 0, load_lrs = 0, load_lrt = 0;
        for (int i = 0; i < count; i++) {
            uint32_t w0 = (uint32_t)MEM_W(i * 8, start);
            uint32_t w1 = (uint32_t)MEM_W(i * 8 + 4, start);
            uint32_t op = w0 >> 24;
            if (op == 0xFD) {
                image = w1;
                loaded = false;
            } else if (op == 0xF5) {
                siz[(w1 >> 24) & 7] = (w0 >> 19) & 3;
            } else if (op == 0xF4) {
                loaded = true;
                load_siz = siz[(w1 >> 24) & 7];
                load_uls = (w0 >> 12) & 0xFFF;
                load_ult = w0 & 0xFFF;
                load_lrs = (w1 >> 12) & 0xFFF;
                load_lrt = w1 & 0xFFF;
            } else if ((op == 0xF2) && loaded) {
                loaded = false;
                uint32_t tile = (w1 >> 24) & 7;
                uint32_t uls = (w0 >> 12) & 0xFFF, ult = w0 & 0xFFF, lrs = (w1 >> 12) & 0xFFF, lrt = w1 & 0xFFF;
                if (ult != load_ult) {
                    continue;
                }
                UncutSize& size = uncut_sizes[{image, tile, uls, ult}];
                int32_t loaded_lrs = loaded_edge(uls, siz[tile], load_uls, load_lrs, load_siz);
                if (loaded_lrs >= 0) {
                    lrs = steady_edge(size.lrs, lrs, (uint32_t)loaded_lrs);
                }
                lrt = steady_edge(size.lrt, lrt, load_lrt);
                MEM_W(i * 8 + 4, start) = (int32_t)((w1 & 0xFF000000u) | (lrs << 12) | lrt);
                size.seen = uncut_calls;
            }
        }
    }
}

namespace {
    // A rectangle of a scene's commands: where its first command is, its tile, and whether it lies in the lower piece
    // of a split screen.
    struct SplitRect {
        int at;
        uint32_t tile;
        bool lower;
    };

    // Draws the rectangles of a scene's commands (start, count) that lie in a split screen's lower piece with their
    // tile unpaired (KEY_LOWER): a copy of the game's last tile setting of that tile, unpaired, before the first of
    // them, and the game's own setting put back before the next of the upper piece and at the end. To make room, the
    // scene's syncs are dropped (RT64 has no use for them); a scene that would still not fit in its own place is left as
    // it was. rects are its rectangles in order.
    void split_pieces(uint8_t* rdram, gpr gfx, gpr start, int count, const std::vector<SplitRect>& rects) {
        std::vector<Command> out;
        out.reserve(count);
        Command set[8] = {};
        bool known[8] = {};
        bool flipped[8] = {};
        size_t next = 0;
        for (int i = 0; i < count; i++) {
            Command command = {(uint32_t)MEM_W(i * 8, start), (uint32_t)MEM_W(i * 8 + 4, start)};
            uint32_t op = command.w0 >> 24;
            if ((op == 0xE6) || (op == 0xE7) || (op == 0xE8)) {
                continue;
            }
            if (op == 0xF5) {
                uint32_t tile = (command.w1 >> 24) & 7;
                set[tile] = command;
                known[tile] = true;
                flipped[tile] = false;
            }
            if ((next < rects.size()) && (rects[next].at == i)) {
                const SplitRect& rect = rects[next++];
                if (known[rect.tile] && (rect.lower != flipped[rect.tile])) {
                    Command setting = set[rect.tile];
                    if (rect.lower) {
                        setting.w1 ^= KEY_LOWER;
                    }
                    out.push_back(setting);
                    flipped[rect.tile] = rect.lower;
                }
                for (int c = 0; c < 3; c++) {
                    out.push_back({(uint32_t)MEM_W((i + c) * 8, start), (uint32_t)MEM_W((i + c) * 8 + 4, start)});
                }
                i += 2;
                continue;
            }
            out.push_back(command);
        }
        for (uint32_t tile = 0; tile < 8; tile++) {
            if (flipped[tile]) {
                out.push_back(set[tile]);
            }
        }
        if ((int)out.size() > count) {
            return;
        }
        for (size_t i = 0; i < out.size(); i++) {
            MEM_W(i * 8, start) = (int32_t)out[i].w0;
            MEM_W(i * 8 + 4, start) = (int32_t)out[i].w1;
        }
        MEM_W(0, gfx) = (int32_t)(start + (gpr)out.size() * 8);
    }
}

extern "C" void mp_hud_uncut_split(uint8_t* rdram, uint32_t key, int32_t lower) {
    uncut[key].lower = lower * 4;
}

extern "C" void mp_hud_uncut_start(uint8_t* rdram, gpr gfx, uint32_t key) {
    GfxCommand command;
    gEXEnable(&command);
    emit(rdram, gfx, &command, 1);
    uncut[key].start = (int32_t)MEM_W(0, gfx);
    zoomed_uncut = zoomed_uncut || (zoomed_start != 0);
}

extern "C" void mp_hud_uncut_rect(uint8_t* rdram, gpr gfx, int32_t ulx, int32_t uly, int32_t lrx, int32_t lry, int32_t s,
                                  int32_t t) {
    // The rectangle just written: gSPTextureRectangle's command, then its texels and its steps in two halves.
    gpr rect = (gpr)(int32_t)MEM_W(0, gfx) - 24;
    uint32_t w1 = (uint32_t)MEM_W(4, rect);
    if ((((uint32_t)MEM_W(0, rect) >> 24) != 0xE4) || (((uint32_t)MEM_W(8, rect) >> 24) != 0xE1) ||
        (((uint32_t)MEM_W(16, rect) >> 24) != 0xF1)) {
        return;
    }
    uint32_t steps = (uint32_t)MEM_W(20, rect);
    GfxCommand commands[3];
    gEXTextureRectangle(&commands[0], G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, ulx, uly, lrx, lry, (w1 >> 24) & 7, s, t,
                        (int16_t)(steps >> 16), (int16_t)(steps & 0xFFFF));
    for (int c = 0; c < 3; c++) {
        MEM_W(c * 8, rect) = (int32_t)commands[c].values.word0;
        MEM_W(c * 8 + 4, rect) = (int32_t)commands[c].values.word1;
    }
}

extern "C" void mp_hud_uncut_end(uint8_t* rdram, gpr gfx, uint32_t key) {
    auto found = uncut.find(key);
    if (found == uncut.end()) {
        return;
    }
    Uncut& scene = found->second;
    gpr start = scene.start;
    gpr end = (int32_t)MEM_W(0, gfx);
    scene.start = 0;
    // A call that drew nothing leaves the rectangles of the last that drew.
    if ((start == 0) || (end <= start) || ((end - start) / 8 > UNCUT_COMMANDS)) {
        return;
    }
    int count = (int)((end - start) / 8);
    steady_sizes(rdram, start, count);
    // The rectangles (gSPTextureRectangle: the command, then its texels and its steps in two halves) in order, each
    // with the texture it was drawn from and the top of the scissor it is drawn in (quarter pixels; 0 where the scene
    // set none before it).
    std::vector<std::pair<int, uint32_t>> rects;
    std::vector<int32_t> scissor_tops;
    uint32_t image = 0;
    int32_t scissor_top = 0;
    for (int i = 0; i + 2 < count; i++) {
        uint32_t op = (uint32_t)MEM_W(i * 8, start) >> 24;
        if (op == 0xFD) {
            image = (uint32_t)MEM_W(i * 8 + 4, start);
        } else if (op == 0xED) {
            scissor_top = (int32_t)((uint32_t)MEM_W(i * 8, start) & 0xFFF);
        } else if ((op == 0xE4) && (((uint32_t)MEM_W(i * 8 + 8, start) >> 24) == 0xE1) &&
                   (((uint32_t)MEM_W(i * 8 + 16, start) >> 24) == 0xF1)) {
            rects.push_back({i, image});
            scissor_tops.push_back(scissor_top);
            i += 2;
        }
    }
    std::vector<UncutRect> drawn;
    drawn.reserve(rects.size());
    std::vector<SplitRect> pieces;
    if (scene.lower > 0) {
        pieces.reserve(rects.size());
    }
    for (size_t r = 0; r < rects.size(); r++) {
        const auto& [i, image] = rects[r];
        uint32_t w0 = (uint32_t)MEM_W(i * 8, start);
        uint32_t w1 = (uint32_t)MEM_W(i * 8 + 4, start);
        uint32_t st = (uint32_t)MEM_W(i * 8 + 12, start);
        uint32_t steps = (uint32_t)MEM_W(i * 8 + 20, start);
        uint32_t tile = (w1 >> 24) & 7;
        int32_t ulx = (int32_t)((w1 >> 12) & 0xFFF), uly = (int32_t)(w1 & 0xFFF);
        int32_t lrx = (int32_t)((w0 >> 12) & 0xFFF), lry = (int32_t)(w0 & 0xFFF);
        int32_t s = (int16_t)(st >> 16), t = (int16_t)(st & 0xFFFF);
        int32_t dsdx = (int16_t)(steps >> 16), dtdy = (int16_t)(steps & 0xFFFF);
        bool lower = (uly >= scene.lower) || (scissor_tops[r] >= scene.lower);
        // One that shows nothing (the game puts both its edges at 0) is left as it is.
        if ((lrx <= ulx) || (lry <= uly)) {
            if (scene.lower > 0) {
                pieces.push_back({i, tile, lower});
            }
            continue;
        }
        int32_t step_s = uncut_step(dsdx), step_t = uncut_step(dtdy);
        int32_t end_s = s + (int32_t)(((int64_t)(lrx - ulx) * step_s) / 128);
        int32_t end_t = t + (int32_t)(((int64_t)(lry - uly) * step_t) / 128);
        const bool cut_s = (ulx == 0) && (dsdx > 0);
        const bool cut_t = (uly == 0) && (dtdy > 0);
        // Its own in the frame before: the nearest drawn from the same texture and tile with the same texels at its
        // lower right, within a texel and the quarter pixels its corner was rounded to.
        const UncutRect* own = nullptr;
        if (cut_s || cut_t || (scene.lower > 0)) {
            int32_t nearest = INT32_MAX;
            const int32_t within_s = 32 + std::abs(step_s) / 64, within_t = 32 + std::abs(step_t) / 64;
            for (const UncutRect& other : scene.before) {
                if ((other.image != image) || (other.tile != tile) || (std::abs(other.end_s - end_s) > within_s) ||
                    (std::abs(other.end_t - end_t) > within_t)) {
                    continue;
                }
                int32_t off = std::abs(other.lrx - lrx) + std::abs(other.lry - lry);
                if (off < nearest) {
                    nearest = off;
                    own = &other;
                }
            }
        }
        // One not in a scissor of the lower piece stays in the piece its own was in, so one whose top crosses the
        // split between game frames keeps its texture and its pair (Vine With Me's winner's band: its strips' tops a
        // row above the split, then two below). Only an own less than its height above or below it, though: the
        // nearest of the same texels can be the other piece's copy of it, where the two pieces show the same rows.
        // Vine With Me's halves draw their trees and canopy from the same textures, and a column of strips scrolling
        // into the lower half took the upper half's column, 121 rows up, for its own: it stayed in the upper piece,
        // and its own after it, for as long as it was drawn. Both halves' strips of that texture were drawn with the
        // game's tile again, and RT64 paired them as one group: as one half scrolled and the other held, a strip of
        // the canopy paired with the strip beside it, and the frames between drew whole rows of it shifted most of a
        // strip's width, at 2048x1080 a few times a race (n64hub/mario-party-3-recomp#472).
        if ((scene.lower > 0) && (own != nullptr) && (scissor_tops[r] < scene.lower) &&
            (std::abs(own->lry - lry) < lry - uly)) {
            lower = own->lower;
        }
        if (scene.lower > 0) {
            pieces.push_back({i, tile, lower});
        }
        // Uncut it begins at the texels its own began at, or at 0, and never past those it shows at 0.
        int32_t s0 = s, t0 = t;
        if (cut_s || cut_t) {
            if (cut_s) {
                s0 = std::min(s, (own != nullptr) ? own->s0 : 0);
            }
            if (cut_t) {
                t0 = std::min(t, (own != nullptr) ? own->t0 : 0);
            }
        }
        drawn.push_back({image, tile, end_s, end_t, lrx, lry, s0, t0, lower});
        // One that was not cut is left as the game drew it.
        if ((s0 == s) && (t0 == t)) {
            continue;
        }
        if (s0 != s) {
            ulx = uncut_edge(s, s0, dsdx);
        }
        if (t0 != t) {
            uly = uncut_edge(t, t0, dtdy);
        }
        GfxCommand commands[3];
        gEXTextureRectangle(&commands[0], G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, ulx, uly, lrx, lry, tile, s0, t0, dsdx,
                            dtdy);
        for (int c = 0; c < 3; c++) {
            MEM_W(i * 8 + c * 8, start) = (int32_t)commands[c].values.word0;
            MEM_W(i * 8 + c * 8 + 4, start) = (int32_t)commands[c].values.word1;
        }
    }
    scene.before = std::move(drawn);
    if (scene.lower > 0) {
        split_pieces(rdram, gfx, start, count, pieces);
    }
}

namespace {
    // A picture the game draws in strips in its own code (mp_hud_loaded_start and mp_hud_loaded_end): the address of
    // the display list's pointer it draws through, and where its commands start, 0 for none.
    gpr loaded_gfx = 0;
    gpr loaded_start = 0;

    // The most commands of a picture mp_hud_loaded_end looks at.
    constexpr int LOADED_COMMANDS = 16384;
}

extern "C" void mp_hud_loaded_start(uint8_t* rdram, gpr gfx) {
    loaded_gfx = gfx;
    loaded_start = (int32_t)MEM_W(0, gfx);
}

extern "C" void mp_hud_loaded_end(uint8_t* rdram) {
    gpr start = loaded_start;
    gpr end = (loaded_gfx != 0) ? (gpr)(int32_t)MEM_W(0, loaded_gfx) : 0;
    loaded_gfx = 0;
    loaded_start = 0;
    if ((start == 0) || (end <= start) || ((end - start) / 8 > LOADED_COMMANDS)) {
        return;
    }
    int count = (int)((end - start) / 8);
    // Each tile's texel size (a SetTile's), and the last LoadTile's rows and columns, in the tile's texel size it was
    // loaded through: none after a LoadBlock or a LoadTLUT, whose extent isn't a rectangle of texels.
    uint32_t siz[8] = {};
    bool load_set = false;
    uint32_t load_siz = 0, load_w = 0, load_h = 0;
    for (int i = 0; i < count; i++) {
        uint32_t w0 = (uint32_t)MEM_W(i * 8, start);
        uint32_t w1 = (uint32_t)MEM_W(i * 8 + 4, start);
        switch (w0 >> 24) {
            case 0xF5:
                siz[(w1 >> 24) & 7] = (w0 >> 19) & 3;
                break;
            case 0xF4: {
                uint32_t uls = (w0 >> 12) & 0xFFF, ult = w0 & 0xFFF, lrs = (w1 >> 12) & 0xFFF, lrt = w1 & 0xFFF;
                load_set = (lrs >= uls) && (lrt >= ult);
                load_siz = siz[(w1 >> 24) & 7];
                load_w = lrs - uls;
                load_h = lrt - ult;
                break;
            }
            case 0xF3:
            case 0xF0:
                load_set = false;
                break;
            case 0xF2: {
                // A tile drawn from what the last LoadTile loaded, in the same texel size, reaching a texel past it.
                uint32_t tile = (w1 >> 24) & 7;
                if (!load_set || (siz[tile] != load_siz)) {
                    break;
                }
                uint32_t uls = (w0 >> 12) & 0xFFF, ult = w0 & 0xFFF, lrs = (w1 >> 12) & 0xFFF, lrt = w1 & 0xFFF;
                uint32_t trimmed_lrs = ((lrs >= uls) && (lrs - uls > load_w)) ? (uls + load_w) : lrs;
                uint32_t trimmed_lrt = ((lrt >= ult) && (lrt - ult > load_h)) ? (ult + load_h) : lrt;
                if ((trimmed_lrs != lrs) || (trimmed_lrt != lrt)) {
                    MEM_W(i * 8 + 4, start) = (int32_t)((w1 & 0xFF000000u) | (trimmed_lrs << 12) | trimmed_lrt);
                }
                break;
            }
        }
    }
}

namespace {
    // A picture the game draws in strips whose rectangles stop short of the rows it loaded (mp_hud_spanned_start and
    // mp_hud_spanned_end): the address of the display list's pointer it draws through, and where its commands start,
    // 0 for none.
    gpr spanned_gfx = 0;
    gpr spanned_start = 0;

    // The most commands of a picture mp_hud_spanned_end looks at.
    constexpr int SPANNED_COMMANDS = 16384;

    // A texel in texture coordinates, of 1/4096ths (s's or t's 1/32 times a column's or line's 1/4 times dsdx's or
    // dtdy's 1/1024), rounded down.
    int64_t spanned_texel(int64_t coord) {
        return (coord >= 0) ? (coord / 4096) : -((-coord + 4095) / 4096);
    }
}

extern "C" void mp_hud_spanned_start(uint8_t* rdram, gpr gfx) {
    spanned_gfx = gfx;
    spanned_start = (int32_t)MEM_W(0, gfx);
}

extern "C" void mp_hud_spanned_end(uint8_t* rdram) {
    gpr start = spanned_start;
    gpr end = (spanned_gfx != 0) ? (gpr)(int32_t)MEM_W(0, spanned_gfx) : 0;
    spanned_gfx = 0;
    spanned_start = 0;
    if ((start == 0) || (end <= start) || ((end - start) / 8 > SPANNED_COMMANDS)) {
        return;
    }
    int count = (int)((end - start) / 8);
    // Each tile's last SetTileSize (its command's index, -1 for none or a LoadTile's), whether it clamps in s and in t
    // (a clamp bit or no mask), and for each SetTileSize the last column and row its rectangles span: INT64_MIN for
    // none drawn yet, INT64_MAX for one that can't be cut (a flipped rectangle, a negative step, a tile that wraps).
    // And the picture each SetTileSize's tile was loaded from (the address of the SetTImg before the last load), and
    // where each picture's tiles start, its first column and row: a texel past a strip's edge that another strip of
    // the same picture starts on is that strip's, not past the picture.
    int size_at[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
    bool clamps[8][2] = {};
    std::unordered_map<int, std::array<int64_t, 2>> reach;
    uint32_t image = 0, loaded = 0;
    std::unordered_map<int, uint32_t> image_of;
    std::unordered_map<uint32_t, std::vector<std::array<int64_t, 2>>> starts;
    for (int i = 0; i < count; i++) {
        uint32_t w0 = (uint32_t)MEM_W(i * 8, start);
        uint32_t w1 = (uint32_t)MEM_W(i * 8 + 4, start);
        switch (w0 >> 24) {
            case 0xF5: {
                uint32_t tile = (w1 >> 24) & 7;
                clamps[tile][0] = (((w1 >> 8) & 2) != 0) || (((w1 >> 4) & 0xF) == 0);
                clamps[tile][1] = (((w1 >> 18) & 2) != 0) || (((w1 >> 14) & 0xF) == 0);
                break;
            }
            case 0xFD:
                image = w1;
                break;
            case 0xF3:
                loaded = image;
                break;
            case 0xF4:
                loaded = image;
                size_at[(w1 >> 24) & 7] = -1;
                break;
            case 0xF2: {
                uint32_t tile = (w1 >> 24) & 7;
                size_at[tile] = i;
                reach[i] = { INT64_MIN, INT64_MIN };
                image_of[i] = loaded;
                starts[loaded].push_back({ ((w0 >> 12) & 0xFFF) >> 2, (w0 & 0xFFF) >> 2 });
                break;
            }
            case 0xE4:
            case 0xE5: {
                uint32_t tile = (w1 >> 24) & 7;
                int at = size_at[tile];
                if (at < 0) {
                    break;
                }
                std::array<int64_t, 2>& last = reach[at];
                if (((w0 >> 24) != 0xE4) || (i + 2 >= count) ||
                    (((uint32_t)MEM_W((i + 1) * 8, start) >> 24) != 0xE1) ||
                    (((uint32_t)MEM_W((i + 2) * 8, start) >> 24) != 0xF1)) {
                    last = { INT64_MAX, INT64_MAX };
                    break;
                }
                // Each axis (s across, t down): the rectangle's first and last edge (10.2), its first texel's
                // coordinate (10.5) and its step a pixel (5.10).
                uint32_t st = (uint32_t)MEM_W((i + 1) * 8 + 4, start);
                uint32_t steps = (uint32_t)MEM_W((i + 2) * 8 + 4, start);
                const int64_t first[2] = { (w1 >> 12) & 0xFFF, w1 & 0xFFF };
                const int64_t edge[2] = { (w0 >> 12) & 0xFFF, w0 & 0xFFF };
                const int64_t coord[2] = { (int16_t)(st >> 16), (int16_t)(st & 0xFFFF) };
                const int64_t step[2] = { (int16_t)(steps >> 16), (int16_t)(steps & 0xFFFF) };
                // A rectangle with no width or height draws nothing, whatever its coordinates say: one cut to the
                // screen's top edge (uly = lry = 0) comes with a t far past the picture's rows, and counting it would
                // keep the tile whole.
                if ((edge[0] == first[0]) || (edge[1] == first[1])) {
                    break;
                }
                for (int axis = 0; axis < 2; axis++) {
                    if (!clamps[tile][axis] || (step[axis] < 0) || (edge[axis] < first[axis])) {
                        last[axis] = INT64_MAX;
                        continue;
                    }
                    // The texels from the first coordinate to where the rectangle's far edge reaches, its last the
                    // one that edge is in (or the one before, where it falls on a texel's start). A rectangle drawn
                    // smaller than its texels (a step of more than a texel a pixel) reaches on the console only the
                    // texel its last pixel samples, a pixel short of its far edge: past that RT64 samples texels the
                    // console never shows.
                    int64_t far = coord[axis] * 128 + (edge[axis] - first[axis]) * step[axis];
                    if ((step[axis] > 1024) && (edge[axis] - first[axis] > 4)) {
                        far = coord[axis] * 128 + (edge[axis] - first[axis] - 4) * step[axis] + 1;
                    }
                    int64_t texel =
                        (far > coord[axis] * 128) ? spanned_texel(far - 1) : spanned_texel(coord[axis] * 128);
                    if (last[axis] != INT64_MAX) {
                        last[axis] = std::max(last[axis], texel);
                    }
                }
                break;
            }
        }
    }
    for (const auto& [at, last] : reach) {
        uint32_t w0 = (uint32_t)MEM_W(at * 8, start);
        uint32_t w1 = (uint32_t)MEM_W(at * 8 + 4, start);
        // The tile's first and last texel each way (SetTileSize's uls, ult, lrs and lrt, 10.2).
        const int64_t first[2] = { ((w0 >> 12) & 0xFFF) >> 2, (w0 & 0xFFF) >> 2 };
        const int64_t tile_last[2] = { ((w1 >> 12) & 0xFFF) >> 2, (w1 & 0xFFF) >> 2 };
        const int shift[2] = { 12, 0 };
        const auto& others = starts[image_of[at]];
        uint32_t cut = w1;
        for (int axis = 0; axis < 2; axis++) {
            if ((last[axis] == INT64_MIN) || (last[axis] == INT64_MAX) || (last[axis] >= tile_last[axis]) ||
                (last[axis] < first[axis])) {
                continue;
            }
            // Another strip of the picture starting on the last texel the rectangles reach or the one after it: the
            // strips meet there, and the game loads the texels past this one's edge to filter across into the next
            // (Picking Panic's sky and canopy, in strips 40 texels each way, each loaded a texel past both edges), so
            // the tile is left reaching them. One starting further on is not met: rows loaded but never drawn
            // (Vine With Me's leaves) are still cut.
            if (std::any_of(others.begin(), others.end(), [&](const std::array<int64_t, 2>& other) {
                    return (other[axis] > first[axis]) && (other[axis] >= last[axis]) &&
                        (other[axis] <= last[axis] + 1);
                })) {
                continue;
            }
            cut = (cut & ~(0xFFFu << shift[axis])) | ((uint32_t)last[axis] << (shift[axis] + 2));
        }
        if (cut != w1) {
            MEM_W(at * 8 + 4, start) = (int32_t)cut;
        }
    }
}

namespace {
    // A picture the game draws in strips from one tile sized at row 0 whatever rows it loaded (mp_hud_rowed_start and
    // mp_hud_rowed_end): the address of the display list's pointer it draws through, and where its commands start, 0
    // for none.
    gpr rowed_gfx = 0;
    gpr rowed_start = 0;

    // The most commands of a picture mp_hud_rowed_end looks at.
    constexpr int ROWED_COMMANDS = 16384;

    // A tile's SetTile, as far as a strip's rows reaching further reads it.
    struct RowedTile {
        uint32_t fmt = 0, siz = 0, line = 0, tmem = 0, cmt = 0, maskt = 0;
    };

    // A SetTileSize at row 0 just after a LoadTile of as many rows elsewhere: its command's index, the rows it is
    // moved to (10.2), and the RDPHALF_1 (its rectangle's s and t) of each texture rectangle drawn from it, whose t
    // goes as far on. -1 for none. The LoadTile's index too, the image it loads from and both tiles' SetTile as they
    // were then, for its rows to reach one further each way (mp_hud_rowed_end).
    struct Rowed {
        int at = -1;
        uint32_t ult = 0;
        uint32_t lrt = 0;
        bool movable = true;
        std::vector<int> halves;
        int load_at = -1;
        uint32_t image = 0;
        RowedTile loaded, drawn;
    };
}

extern "C" void mp_hud_rowed_start(uint8_t* rdram, gpr gfx) {
    rowed_gfx = gfx;
    rowed_start = (int32_t)MEM_W(0, gfx);
}

extern "C" void mp_hud_rowed_end(uint8_t* rdram) {
    gpr start = rowed_start;
    gpr end = (rowed_gfx != 0) ? (gpr)(int32_t)MEM_W(0, rowed_gfx) : 0;
    rowed_gfx = 0;
    rowed_start = 0;
    if ((start == 0) || (end <= start) || ((end - start) / 8 > ROWED_COMMANDS)) {
        return;
    }
    int count = (int)((end - start) / 8);
    // The rows each image's LoadTiles in the span load, from the first to the last (10.2): as far as a strip's rows
    // reach.
    std::vector<std::pair<uint32_t, std::pair<uint32_t, uint32_t>>> image_rows;
    auto rows_of = [&](uint32_t image) -> std::pair<uint32_t, uint32_t>* {
        for (auto& rows : image_rows) {
            if (rows.first == image) {
                return &rows.second;
            }
        }
        return nullptr;
    };
    {
        uint32_t image = 0;
        for (int i = 0; i < count; i++) {
            uint32_t w0 = (uint32_t)MEM_W(i * 8, start);
            uint32_t w1 = (uint32_t)MEM_W(i * 8 + 4, start);
            if ((w0 >> 24) == 0xFD) {
                image = w1;
            }
            else if ((w0 >> 24) == 0xF4) {
                uint32_t ult = w0 & 0xFFF, lrt = w1 & 0xFFF;
                if (lrt < ult) {
                    continue;
                }
                if (auto* rows = rows_of(image)) {
                    rows->first = std::min(rows->first, ult);
                    rows->second = std::max(rows->second, lrt);
                }
                else {
                    image_rows.push_back({image, {ult, lrt}});
                }
            }
        }
    }
    Rowed rowed[8];
    // Each tile's SetTile, and the one the last LoadTile loaded through as it was then.
    RowedTile tiles[8];
    RowedTile load_tile;
    // Moves a tile's SetTileSize and its rectangles' t onto the rows it loaded, when every rectangle drawn from it
    // can be: the tile samples t less its top row, so each draws the same texels. Its LoadTile and SetTileSize also
    // reach a row further each way, as far as the image's other strips load, so the filter at a strip's top and
    // bottom edges reads the rows of the strips beside it rather than its own edge row again: Spotlight Swim's light,
    // two rows of 160 by 120 a strip four lines high, was filtered down each strip and stepped at the next, a hard
    // edge every four of the screen's lines (36 pixels at 2160 lines), banded across the lights. The rectangles' t
    // stay at the strip's own rows, so each draws the same texels as before, only filtered on into the next. Left at
    // its own rows where the tile wraps or mirrors in t, doesn't sample what the LoadTile loaded, or where the extra
    // rows don't fit in TMEM.
    auto move = [&](uint32_t tile) {
        Rowed& r = rowed[tile];
        if ((r.at >= 0) && r.movable && !r.halves.empty()) {
            uint32_t ult = r.ult, lrt = r.lrt;
            const std::pair<uint32_t, uint32_t>* rows = (r.load_at >= 0) ? rows_of(r.image) : nullptr;
            const RowedTile& drawn = r.drawn;
            if ((rows != nullptr) && ((ult & 3) == 0) && ((lrt & 3) == 0) && (drawn.line == r.loaded.line) &&
                (drawn.tmem == r.loaded.tmem) && (drawn.line > 0) && ((drawn.maskt == 0) || (drawn.cmt & 2))) {
                uint32_t reach_ult = (ult >= rows->first + 4) ? ult - 4 : rows->first;
                uint32_t reach_lrt = std::min(lrt + 4, rows->second);
                // TMEM's 512 words, half of them for a colour-indexed or 32-bit texture.
                uint32_t words = ((drawn.fmt == 2) || (drawn.siz == 3)) ? 256 : 512;
                if (((reach_ult != ult) || (reach_lrt != lrt)) &&
                    (drawn.tmem + drawn.line * ((reach_lrt - reach_ult) / 4 + 1) <= words)) {
                    uint32_t l0 = (uint32_t)MEM_W(r.load_at * 8, start);
                    uint32_t l1 = (uint32_t)MEM_W(r.load_at * 8 + 4, start);
                    MEM_W(r.load_at * 8, start) = (int32_t)((l0 & ~0xFFFu) | reach_ult);
                    MEM_W(r.load_at * 8 + 4, start) = (int32_t)((l1 & ~0xFFFu) | reach_lrt);
                    ult = reach_ult;
                    lrt = reach_lrt;
                }
            }
            uint32_t w0 = (uint32_t)MEM_W(r.at * 8, start);
            uint32_t w1 = (uint32_t)MEM_W(r.at * 8 + 4, start);
            MEM_W(r.at * 8, start) = (int32_t)((w0 & ~0xFFFu) | ult);
            MEM_W(r.at * 8 + 4, start) = (int32_t)((w1 & ~0xFFFu) | lrt);
            for (int half : r.halves) {
                uint32_t h1 = (uint32_t)MEM_W(half * 8 + 4, start);
                int32_t t = (int16_t)(h1 & 0xFFFF) + (int32_t)r.ult * 8;
                MEM_W(half * 8 + 4, start) = (int32_t)((h1 & 0xFFFF0000u) | ((uint32_t)t & 0xFFFF));
            }
        }
        r = Rowed();
    };
    // The last LoadTile's rows and texel size, its index and the image it loaded from: none after a LoadBlock or a
    // LoadTLUT.
    bool load_set = false;
    uint32_t load_siz = 0, load_ult = 0, load_lrt = 0, image = 0;
    int load_at = -1;
    for (int i = 0; i < count; i++) {
        uint32_t w0 = (uint32_t)MEM_W(i * 8, start);
        uint32_t w1 = (uint32_t)MEM_W(i * 8 + 4, start);
        switch (w0 >> 24) {
            case 0xFD:
                image = w1;
                break;
            case 0xF5: {
                RowedTile& t = tiles[(w1 >> 24) & 7];
                t.fmt = (w0 >> 21) & 7;
                t.siz = (w0 >> 19) & 3;
                t.line = (w0 >> 9) & 0x1FF;
                t.tmem = w0 & 0x1FF;
                t.cmt = (w1 >> 18) & 3;
                t.maskt = (w1 >> 14) & 0xF;
                break;
            }
            case 0xF4: {
                uint32_t tile = (w1 >> 24) & 7;
                move(tile);
                load_ult = w0 & 0xFFF;
                load_lrt = w1 & 0xFFF;
                load_set = load_lrt >= load_ult;
                load_siz = tiles[tile].siz;
                load_tile = tiles[tile];
                load_at = i;
                break;
            }
            case 0xF3:
            case 0xF0:
                move((w1 >> 24) & 7);
                load_set = false;
                break;
            case 0xF2: {
                uint32_t tile = (w1 >> 24) & 7;
                move(tile);
                uint32_t ult = w0 & 0xFFF, lrt = w1 & 0xFFF;
                // At row 0 as well, the picture's first strip, whose rows can reach down.
                if (load_set && (ult == 0) && (tiles[tile].siz == load_siz) && (lrt == load_lrt - load_ult)) {
                    rowed[tile].at = i;
                    rowed[tile].ult = load_ult;
                    rowed[tile].lrt = load_lrt;
                    rowed[tile].load_at = load_at;
                    rowed[tile].image = image;
                    rowed[tile].loaded = load_tile;
                    rowed[tile].drawn = tiles[tile];
                }
                break;
            }
            case 0xE4:
            case 0xE5: {
                Rowed& r = rowed[(w1 >> 24) & 7];
                if (r.at < 0) {
                    break;
                }
                // gSPTextureRectangle's RDPHALF_1 (s and t) and RDPHALF_2 (the steps), with room for t to go on.
                if ((i + 2 >= count) || (((uint32_t)MEM_W((i + 1) * 8, start) >> 24) != 0xE1) ||
                    (((uint32_t)MEM_W((i + 2) * 8, start) >> 24) != 0xF1) ||
                    ((int32_t)(int16_t)((uint32_t)MEM_W((i + 1) * 8 + 4, start) & 0xFFFF) + (int32_t)r.ult * 8 > INT16_MAX)) {
                    r.movable = false;
                    break;
                }
                r.halves.push_back(i + 1);
                break;
            }
        }
    }
    for (uint32_t tile = 0; tile < 8; tile++) {
        move(tile);
    }
}
