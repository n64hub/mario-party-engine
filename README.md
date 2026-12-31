# Mario Party engine

> **Made with AI.** Almost all of the code, documentation and tests in this repo were written by AI agents
> (Claude), directed and play-tested by a person. None of it is offered to the upstream projects it builds on, which
> don't take AI-written code.

The code the static recompilations of the N64 Mario Party games share, written once:
[Mario Party: Recompiled](https://github.com/n64hub/mario-party-recomp),
[Mario Party 2: Recompiled](https://github.com/n64hub/mario-party-2-recomp) and
[Mario Party 3: Recompiled](https://github.com/n64hub/mario-party-3-recomp). The three games are built on Hudson's
engine, and their decompilations name the same code differently, so what is here is written against a short header of
each game's names. Each game has this repo as a submodule, `lib/mario-party-engine`, pinned at a commit.

It holds no ROM and nothing made from one, and builds only as part of a game.

## What is here

- `src/process_threads.cpp` and `patches/process.c`: the engine's process scheduler on native threads, one per live
  process, run one at a time, on the desktop and in a browser alike ([docs/processes.md](docs/processes.md)).
  `src/process_threads.h` declares `mp_prc_started()` for a game's own code: the processes that have started, so a
  game knows when a snapshot of RDRAM holds all of its state (for netplay).
- `src/process_coroutines.cpp`, `src/netplay/rollback_proof.cpp` and `cmake/rollback_proof.cmake`: a test build for
  Linux, off by default, that puts the processes on coroutines, goes back a few frames each frame and checks that they
  come out the same when run again ([docs/netplay-rollback.md](docs/netplay-rollback.md)).
- `patches/camera_view.c`: a camera's view past 4:3, its scissor to the window's edges and a board's pan moved from
  its viewport into its projection, so the 3D widens without stretching and pans with the board at the display's rate.
  A game's patches of the two functions that start a camera's view call it. In a scene drawn at 4:3, a camera's
  scissor 8 pixels inside the screen (Mario Party 3's opening), which a TV's overscan hid, is the whole screen's, so
  its 3D reaches the edges its background picture does. A scene a game's patch names has its 3D cut at the bottom of the
  console's overscan border, where its 3D below it shows what a TV's overscan hid (Mario Party's Mini-Game Stadium
  results, whose coin columns go on down under the podiums to the screen's last line). In a 4:3 scene whose sides a
  zoomed picture fills, a split screen's pieces are widened over it as any other's are, their shapes kept (Mario
  Party's Tipsy Tourney's four views); one a game's patch names (`camera_view_split_4x3`) has them drawn so at 4:3's
  size while its sides are black.
- `patches/board_back.c`: a board's background past 4:3, the tiles a game's patch picks drawn as quads at their
  places on the map, kept to the picture's aspect and moved by an interpolated scroll. A map no wider than 4:3 (a
  board's opening scene), or a scene a game's patch says the game draws at 4:3 (board_back_scene_widest), keeps black
  at the window's sides, and the camera's view, the HUD and a screen wipe stay inside 4:3 with it. A scene a game's
  patch says is drawn no wider than an aspect past 4:3, a stage whose 3D ends short of a wide window's edges, is drawn
  to the window's edges up to that width, with black only past it. The wipe between turns, which closes the board
  camera's scissor, takes the map away with the 3D, its black out to the window's edges, and the 3D keeps its width
  as it goes. Tiles a game draws see-through (Mario Party's board ending, at an alpha of 0x60 and 0xC0) have no
  black behind them (board_back_begin_blended), so that they blend over the frame before's picture and come to their
  full brightness as on a console, rather than drawn dim over black around the game's own opaque picture. A tile can be
  drawn from a 32-bit picture of it (board_back_tile_around), which Background Colors makes.
- `src/hud.cpp`: a board's HUD past 4:3, the four players' panels drawn at the window's left and right edges, sliding to
  the 4:3 middle in a straight line as they gather round a minigame's VS badge (with
  their items, those drawn as triangles too, the hand that carries one out and an item flown to another panel, each in
  the straight line the board moves it in, which a game's hook gives with `mp_hud_item_carry`), and a
  picture as wide as the screen (a minigame's sky) stretched over the window wherever the game puts it, through hooks
  in the sprite manager, whose code is the decompilations' asm. The letters of the game's big messages (WINS! after a
  minigame), which come in from five times their size, reach out to the window's edges rather than stop at 4:3's, as
  does any other sprite in the 4:3 middle that crosses its edges (Shell Game's coins), and only such a one: each drawn
  so adds commands to the game's display list, which the game sizes for its own.
  A sprite half the screen wide and as tall as it is a half's picture, stretched over its half of the window (Mario
  Party's pause menu's Item List tint, `mp_hud_sprite_height`). Of a window's pictures only its tint, one all of one
  colour, is stretched; its other sprites, its text among them, stay in the 4:3 middle in line with each other, cut to
  where its tint is stretched to, so none of a menu's page parked off the screen or sliding in is drawn in the window's
  sides over the other page (`mp_hud_sprite_texels`, `mp_hud_sprite_groups`), and one crossing 4:3's edges reaches past
  them inside its tint as the sprites above do, so a page sliding across the window isn't cut off at 4:3's edges.
  A minigame's corner HUD (each player's name and coins in Mario Party's Grab Bag, Crane Game and Bash 'n' Cash) is
  drawn at the window's sides, as far in from its edges as from 4:3's. A HUD box a minigame draws in its own code can
  be moved to the window's left or right edge while its scene is zoomed out to it, as far in as from 4:3's nearer edge
  (Mario Party 3's Picking Panic fruit counters, at the top left of each team's half: `mp_hud_side_span_start`,
  `mp_hud_side_span_end`). A bar across the screen (Bobsled Run's progress
  bar between its two views, in Mario Party and Mario Party 2) is stretched over the window from edge to edge, its racers' icons, start and finish going
  across it with it, and each racer's head staying where the game puts it on its sled (`mp_hud_bar_follow`).
  A sprite drawn magnified a few rows at a time (the sky behind a minigame's rules, Cast Aways' sky at 13/6 times its
  height) is filtered across each join of its strips, with no hard line along it. One whose strips are edged part way
  down a line (Mario Party 2's Honeycomb Havoc sky) has its edges moved onto lines' tops and joined so too, with no
  smeared band at each strip. One drawn a few rows at a time in triangles rather than texture rectangles (Mario Party
  3's Log Jam hills and grass, zoomed past 4:3) is joined so too, each strip and join drawn from vertices of its own
  put at the top of the frame's display list (`mp_hud_sprite_list`). One drawn in strips that grows or
  shrinks (Mario Party's text windows as they open and close, Mario Party 3's title logo as it bounces) grows or
  shrinks whole in the frames between the game's too, not at the game's rate, with no line between its strips.
  A scene a game draws as texture rectangles in its own code at a scale that changes (Mario Party 3's Vine With Me
  zooming in on its winner) is drawn where the game puts it in the frames between the game's while it zooms, not
  some of its pieces at the size before and the rest at the new one (`mp_hud_rescaled_start`, `mp_hud_rescaled_end`).
  Drawn uncut and zoomed to a wide window's sides, its strips keep the tiles they have at 4:3 as it zooms, not cut a
  texel shorter in one frame and whole in the next, so none of them stands ahead of the rest in the frames between.
  A scene whose function leaves out a piece that is off the screen has it drawn there too, at the edges the game worked
  out for it, so nothing is missing at the side it left by in the frames between (Mario Party 3's Toadstool Titan
  zooming in on its winner: `mp_hud_uncut_rect`).
  Strips whose rectangles stop short of the rows or columns they load (Vine With Me's leaves, Picking Panic's bushes)
  are clamped at the last row and column they draw, so a high resolution doesn't filter in a line of what lies past
  them (`mp_hud_spanned_start`, `mp_hud_spanned_end`). One drawn smaller than its texels is clamped at the texel its
  last pixel samples, as far as the console shows it (Messy Memory's glove cursors as FINISH shrinks them, sized a
  texel past their picture).
- `src/wipe.cpp`: a screen wipe past 4:3, its colour (an iris's black around the shape, a fade) drawn out to the
  window's left and right edges, through hooks in the wipe module, whose code is the decompilations' asm. A shape
  wipe's shape (a star, a circle) is made as many times larger as the picture is wider than 4:3, so it sweeps past the
  window's corners where the game sized it for 4:3's, and is drawn where the game put it in the frames between the
  game's, as the colour round it is, where RT64's rect interpolation drew it between two sizes. Mario Party 3's star
  grid, rings of tiled stars and then of colour growing out from the middle, goes on in rings past 4:3 to the window's
  edges (`mp_wipe_star_stars`, `mp_wipe_star_colour`), each ring's columns placed with no origin as the game's own
  rings are, so they meet on the same pixel. In a 4:3
  picture it draws black over the window's sides at the end of each frame, over whatever the scene drew there, and a
  fade of the whole screen under a scissor of the whole screen (Mario Party 3's opening draws its flash of white under
  a scissor 8 pixels inside it). The screen's outermost lines and columns a game's patch names for a scene
  (`recomp_picture_overscan`), which a TV's overscan hid and where the scene shows something wrong, are black with the
  sides (Mario Party 3's Picking Panic, whose stripe between its teams stays on the last two lines for its winners, and
  Awful Tower, whose rightmost quarter shows another picture in the last two columns).
  `src/display_list.h` is what it and `src/hud.cpp` write into a game's display list with.
- `src/model_textures.cpp`: a 3D model's texture loaded no further than its own last column and row. For a part that
  draws a piece of a big texture, the engine loads the texels its vertices reach, and a vertex on the texture's edge
  reached one row past it: RT64 filtered the edge with the heap's bytes there, and Mario Party 3's RESULTS showed a
  row of specks of every colour under each rank box's bevel (`mp_model_tile_bounds`). Its 1st to 4th boxes are also
  kept off that row by the game's own patch on their models (`patches/rank_uv_fix.c`); the WON! box is this file's alone.
- `src/model_ids.cpp`: a 3D model's parts paired with their own between the game's frames, each part's matrix tagged
  with an ID of its model and its part (gEXMatrixGroup), through hooks in the model walk and the draw of its queue,
  whose code is the decompilations' asm. RT64 otherwise guesses the pairs among draws that look alike, and paired a
  character's head with its neighbour's in the frames between the game's (Mario Party 3's opening, as the toy box
  comes down). A part's ID holds the camera too, as each camera of a screen split between players draws it again, and
  a copy's number, as a model can draw one part at several of its nodes (Mario Party 1's Coin Block Bash, its
  coins, coin bags and field): under one ID, a copy was drawn in the frames between partway to another copy. A copy
  takes the number of the one the frame before it lies nearest, so a block that breaks takes only its own number with
  it. A part that blinks, moved far and back to its place of the frame before that, is drawn at its own matrix, not
  halfway between (a player the hammer hit in Coin Block Bash, which the game hides by moving them near the eye every
  other frame). A camera that cuts to another shot, told by its view's jump (`mp_model_camera`, which a game's patch calls with the
  camera's view and projection as it sets it up), has its parts drawn at the new shot, not swept partway to it (Mario
  Party 2's opening), and a board's camera and its map cut together (`mp_model_camera_backdrop`), the two one picture. So is a model a game or a
  patch says leapt (`mp_model_leapt` in a hook, `recomp_model_leapt` in a patch, with the model's slot), however short
  the way: a cursor that hops from one thing to the next goes no farther than a model that walks (the target of Mario
  Party 1's cannons on Wario's Battle Canyon, halfway between two spaces). So is a part turned more than 75 degrees in a frame, which is the game putting it somewhere,
  not a turn, and with it every part at its place, so what the game draws as one thing in two models stays in one
  piece (Mario Party 3's party setup: its spinning star, and the BONUS dial it swaps in for the star's back). A limb's
  turn is told against its body too, so a player who sets off round a bend is still moved partway: the bend turns his
  body, his swinging leg and his shadow in one frame (Wario on Mario Party 1's Wario's Battle Canyon). A figure's arm
  or leg that starts a swing that far, or turns one back, is moved partway with its body, and where it can't be (a half
  turn), the whole figure is drawn at its new pose, so no frame shows it in two poses (the players setting off on Mario
  Party 3's board at Fast). Where
  most of a camera's parts turned in a frame, the camera turned, and every part of it is moved partway in the frames
  between, not put at its new place where it moved far after resting, as RT64 otherwise does: the camera's view is in
  each part's matrix, so as a camera turned from rest the far parts jumped and the near ones didn't (Mario Party 1's
  Mini-Game House, its red door out of its archway as the camera turned to the Pot o' Skills or the table). So is
  every part where most of a camera's parts moved 5 units or more in a frame, as where the camera moves: RT64 keeps no
  step for a part moved partway outright, so in a frame where the turned count tipped under half mid-move, the parts
  were put at their new place again (Mario Party 1's Mushroom Mix-Up, its characters' feet in the mushroom they stand
  on as its opening's camera moved). Where the camera neither turned nor moved, the engine chooses each part's
  place by RT64's own rule on the part's own steps, but a part has to move 5 units before its turn counts: RT64
  divided a step by its turn's cosine first, so a part easing to a stop and turning back read as a jump, and was put
  at its new place while its neighbours were drawn partway (Mario Party 3's Frigid Bridges, a dark hairline across
  the bridge at a join between its ice blocks). Nor is a part that eased to a stop, turned back, and then set off past
  where it turned taken for one put back on a loop: Mario Party 1's opening bobs its star and then sends it up, and the
  frame between drew it already 20 units up where the game's own frame had it still. A part whose move is only its
  model's, as where the model snaps back to its size about another of its parts drawn before it, jumped as that part
  did: Mario Party 3's file select put its chest's lid at its new place and drew the body partway as a file was
  picked, the sky through a gap between them.
  Nor is a part that went with another model's part of its camera taken for one put back, nor a slot whose first part
  went so for a new model: a camera that sets off at once, or turns back from a shake, moves everything in its view
  alike. Mario Party 1's Bash 'n' Cash orbits its camera round the player in the Bowser suit and then pulls back, and
  the frames between drew the suit, and then the room, at the new place while the rest went partway. Telling a slot so
  needs its queued parts' matrices (`mp_model_queued_at`, which a game's hook calls after `mp_model_queued`). A model
  held at a part of another, queued in its walk, is tagged with its own model as a loose part is: that player's own
  head, in the suit's mouth, was drawn apart from the suit.
  A model the game loads again into its slot, its data at a new address with the same parts and its pose going on,
  keeps its parts' IDs where its first part drawn goes on from the frame before: with IDs of their own, its parts
  were drawn in the frame between at the new frame's matrix (Mario Party 1's Skateboard Scamper, each racer as the
  intro's camera pans, Yoshi's shoe sunk into the board).
  Slots that trade places are told apart by where their parts are, whether they draw one data (Mario Party 3's Vine
  With Me, its vines) or models that only look alike: Ridiculous Relay draws the first enemy on its upper screen
  through the first of a few models loaded apart, so as one went out at the left, the next stood still for a frame.
  A model whose part numbers the game deals on along it (a rope's) is paired by that deal: at each pull, Mario Party
  3's Thwomp Pull drew its ropes dashed in the frame between, or with a piece broken off by the outer Thwomps. A slot
  whose model was dealt on keeps that model: the ropes start at one knot, and told by its first part alone, a rope
  went on as its neighbour. The deal needs the queued parts' matrices too (`mp_model_queued_at`, or
  `mp_model_queued_matrix` for a game whose slots don't tell its camera's way), as do the look-alike models trading
  places. Every other part keeps its number, however far it went: paired by where they lay, the parts of a model that
  jumped, slid by or took another pose went on as each other, Mario Party 2's Toad coming apart as he jumped. Nor does
  a part that moved onto where another still stands take that one's place: the pull's middle Thwomp, lurched onto such
  a part, was put at its new place while the two beside it went halfway.
  A minigame's own effects, drawn from a table of its own outside the model walk (`mp_effect_push`, `mp_effect_pop`),
  are tagged a slot each, and drawn at their own matrix where a slot is new or handed on to another effect: untagged,
  Coin Block Bash's coins, puffs and shadows were paired with each other as they came and went, a coin drawn huge and
  a shadow stretched into a line across the field in the frames between.
  A course's parts, which a minigame's course draw queues for each camera outside the models' walk (`mp_model_course`
  and `mp_model_course_end` around it), are tagged with the camera, their model and their part: untagged, Bobsled
  Run's look-alike wall bricks were paired with the other view's or a neighbour's, and the walls came apart at their
  seams in the frames between. A part's ID has the matrix it is drawn through too, numbered as the nearest of
  the frame before: Bobsled Run draws both views' cells with one camera, each view through its own matrix.
  And as the queue's draw pops a part, Mario Party 1's Boo, see-through, has his body write depth, so the thin strip
  where his cheek lies over his side isn't blended twice, a line across him at a high resolution.
  A part drawn again at its matrix of the queue after its own draw (`mp_model_again`, `mp_model_again_pop`) is tagged
  as that part, in an ID of its own that is interpolated as the part is: Mario Party 1's Crane Game draws the claw's
  shadow on what lies under it as those parts again, a decal, and untagged, a frame between drew a part's shadow off
  the part, so the decal drew nothing there and the shadow on a character under the claw was gone for that frame.
  Each part's shadow is a test of depth instead, at a projection that puts it a hair nearer: RT64's decal passed
  faces seen almost edge on through the faces in front of them, dark lines at a high resolution down and inside the
  green pipe (its inner walls) and across a character under the claw (a leg's through the shoe in front of it).
  A model whose texture the game scrolls (`mp_model_scrolled`, with the texture's size) has its texture coordinates
  interpolated too, the step wrapped at the texture's size: Mario Party 1's green-screen intro scrolls its backdrop,
  and untagged, every frame between drew it where the frame before had it, the whole picture held. A model linked to
  a scrolled one (another slot drawing the same data) takes its scroll too: Mario Party 3's Cheep Cheep Chase
  scrolls one water tile and draws the other three as copies linked to it.
- `src/model_tiles.cpp`: a 3D model's texture clamped where its triangles' part of it ends, so the bilinear filter
  mixes in nothing of the picture past it on a sheet of pictures: drawn above the console's resolution, the row past a
  picture's edge showed as a thin line along it (Mario Party 3's castle windows on the Mode Select screen). It reads the
  texture, its tile and the batch's vertices from the commands the model builder writes for each batch of triangles,
  through hooks a game puts at the builder's start and end (`mp_model_tiles_start`, and `mp_model_tiles_end` with the
  vertex buffer the batch's segment-1 addresses are in), and rewrites the tile's size and the
  vertices' coordinates in place, adding nothing to the display list. Two more hooks are for a game that builds its
  models part by part: `mp_model_tiles_copied` where a part's list is copied to its own memory, and
  `mp_model_tiles_model` where a model's build starts.
- `patches/pad.c`: the controllers' setup, with the lock the controllers' reads take made before the reads start,
  not after: a read between the two waited on the lock for good at boot, and the game with it.
- `patches/sound_end.c`: the sound's end at a scene change, in a game that names it (`SOUND_END`), waits for the last
  sound task to be answered before the sound is started again in the same memory. A busy host can run that task later
  than a console's RSP does: its answer then came to the new sound, which had one task too many out from there on. With
  the game's threads held up as well, the sound could stop for good, with a scene that waits for it staying black, or
  the game could crash on a command list written over while it was read.
- `patches/gfx_tasks.c`: a frame's 3D sent to the RSP as one task, in a game that names its send (`GFX_TASK_SEND`).
  The model walk ends a task each time the next model is drawn with another of the 3D microcodes (F3DEX2,
  F3DEX2.NoN, F3DLX2.Rej), so how many tasks a frame's 3D took changed with the models drawn, and RT64, which pairs a
  frame's tasks with the frame before's by their places, paired a 3D task with another frame's sky and drew its
  models at the game's rate in the frames between (Mario Party 3's Parasol Plummet at 120 Hz). Such tasks are joined,
  the end of each one's display list rewritten to switch the near plane's clipping as the next one's microcode does.
- `patches/display_lists.c`: a game's frame display lists moved to lists of twice their size (`display_lists_grow`,
  which a game's hook calls where the game sets them up for a scene). `src/model_ids.cpp` leaves a part untagged where
  its tag would leave less than a quarter of the list after it, and in Mario Party 3's Parasol Plummet, its list 4,096
  commands, 33 to 47 parts a frame were left so: the falling players and parasols, drawn at the game's rate at 120 Hz.
- `src/aspect_ratio.cpp`: the aspect ratio the picture is drawn at, the window's with Aspect Ratio Expand, for a
  patch that has to know how far past 4:3 the window shows (Mario Party's board camera, kept where the wider picture
  stays on the map), and for `src/hud.cpp`, whether a scene drawn no wider than an aspect past 4:3 stops short of the
  window's edges. Its `mp_picture_widening()`, how many times wider than 4:3 the picture is, is for a game's hook
  that stretches a reach the game sized for 4:3 (Mario Party 3's Cheep Cheep Chase, its course pieces and props).
- `docs/mods.md`: installing and making a mod for the three games' desktop builds, what each game gives a mod, and
  an example.
- `docs/mouse_keyboard.md`: what playing the three games with a mouse and keyboard would take (none of it built
  yet): how input reaches them today, the ways a mouse could drive a minigame, which minigames need one, and the work.
- `src/board_options.cpp`: the board's two options on the General tab, Board Movement and Map Scrolling, each
  Original (as on the console, the default) or Fast: their names, values and wording, the same in every game, and what
  a game's hooks ask of them. Fast board movement walks from space to space in half the time, Fast map scrolling moves
  the map's view twice as fast.
- `src/character_models.cpp`: Character Models on the General tab, High Detail (the default) or Original: its name,
  values, wording and key, the same in every game that draws the high detail models, and `mp_character_models::high()`
  for the game's own code that swaps a scene's character models for the high detail ones. Mario Party 3 and Mario
  Party do (`src/game/character_models.cpp` in each).
- `src/window_text.cpp` and `patches/window_text.c`: Message Box Text on the General tab, Original (as on the
  console, the default) or Hide During Animation: a message box's text shown once the box is fully open and hidden as
  it starts to close, rather than drawn squashed with the box as it grows and shrinks (or swings in, Mario Party's
  Koopa on a board). The option's name, values, wording and key, and the rule (`window_text_scaled`,
  `window_text_showing`, `window_text_hiding`), which a game's patches of its boxes' scale and of its sprites' show and
  hide call; built where a game's `engine_names.h` names its boxes (`WINDOW_TEXT_WINDOWS`).
- `src/input_lag.cpp`: Input Lag on the Graphics tab of a desktop build. Reduced, the default, shows each frame at the
  display's next refresh after RT64 has drawn it: the graphics thread takes the frame's display lists as soon as the
  game sends them and swaps the frame in as soon as it is drawn (a game's us.toml hooks the tests of its loop's two
  retrace waits and asks `mp_input_lag_reduced()` whether to skip them), the runtime presents it at the swap
  (`ultramodern::set_present_at_swap`), and RT64 presents it in place of the last frames interpolated from the one
  before (RecompFrontend's `set_newest_frame_first`). From the game's read of the controllers to the present, a
  median of 14 ms in each game's minigames on a 60 Hz display; Original keeps the console's waits, 20-53 ms.
- `src/console_grain.cpp`: Console Grain on the Graphics tab, Off by default. On draws the fine grain the console
  adds to a draw that asks the RDP to dither its colours with noise (Mario Party 3's Millennium Star bursting in its
  opening story, and plenty of ordinary 3D) on every such draw, 3D too, a console pixel big and new each game frame,
  as strong as an emulator's (RecompFrontend's `set_console_grain`, RT64's `ditherNoise.consoleStrength` at 2). Off
  keeps RT64's own noise, only on 2D that doesn't use depth and a pixel of the output big.
- `src/background_colors.cpp` and `src/background_tiles.cpp`: Background Colors on the Graphics tab, Full Color (the
  default) or Original: a board's background drawn in every color its picture is stored with, 8 bits each of red, green
  and blue and the color blended between its samples, where the console cuts it to 5 bits and one color for each two
  pixels. Hooks in a game's tile decoder keep each tile's samples as the game decodes it, the game's own pixels
  untouched, and `patches/board_back.c` draws the tile from a 32-bit picture made of them.
- `src/texture_filter.cpp`: Nearest as the default of RecompFrontend's Texture Filtering (on every recomp's Graphics
  tab, Original by default there): every texture drawn sharp, its pixels square, 3D models' too. A settings file
  from a build that saved every option, Original among them, is read as Nearest until its next save.
- `src/default_controls.cpp`: the default bindings, where they differ from RecompFrontend's: the pad's B is the game's
  B (and the menus' Back), its X is C Right, and Fast-Forward is the right shoulder button and Tab. A desktop build
  saves every binding, so a player with a saved file keeps theirs until Reset to defaults on the Controls tab; only
  Fast-Forward, which an older file doesn't have, takes its defaults.
- `src/fast_forward.cpp`: Fast-Forward, a button to hold that plays the game three times as fast, for what a player
  has seen before (the computer players' turns, the bank, the board's events). The retraces come three times as often
  (`ultramodern::delay_vis`), so the game does all its work and nothing is skipped; its sound thread makes sound at
  the console's pace all the same (`mp_fast_forward_sound_due`), so music and effects keep their speed and pitch. A
  song's fade, which a scene change waits for, is as short as the faster game expects (`mp_fast_forward_fade_frames`).
  RT64 is told the speed (`recompui::renderer::set_game_speed`, in a RecompFrontend that has it), and spaces the frames
  it shows and interpolates by it. Three options on the General tab: Fast-Forward Speed, 2x to 5x,
  Fast-Forward Button, Hold or Toggle (one press on, the next off), and Fast-Forward Volume, 0 to 100% of the main volume. Off in an online match and while a menu is open.
  The input is RecompFrontend's `RECOMPINPUT_FAST_FORWARD`.
- `src/rewind.cpp`, `src/process_rewind.cpp` and `src/rewind_keep.h`: Rewind and Save States, an option of the desktop
  builds, off by default: a button held takes the game back through its last minutes, and another keeps one moment to
  return to. With it on, the game's threads and processes are coroutines whose stacks can be copied
  ([docs/rewind.md](docs/rewind.md)).
- `src/launcher_background.cpp`: a picture behind the launcher's menu, where RecompFrontend draws a plain dark
  colour, covering the window, with the menu's text outlined so it reads on it. Each game passes its own picture.
- `src/launcher_rom.cpp`: a ROM given on the command line (`--rom=<path>`), taken as the launcher menu's Select ROM
  takes one (checked, put in order and stored), so a launcher that keeps the player's ROM (a game's
  `recomplauncher.json`, which passes `--rom={input:game}`) starts the game with it and the menu offers Start Game.
  A wrong file is refused with its reason on stderr. A game calls `mp_launcher_rom::import(argc, argv, game_id)` in
  its main once it has registered its games.
- `src/crash_report.cpp`: a crash's report in a desktop build. A fault, an abort, an uncaught C++ exception or an error
  the program finds and ends on (`mp_crash_report::fail(message)`, the message in the report, and no destructors run)
  writes `crash-<time>.txt` into the folder the game names: the game and version, the system's, the exception or signal,
  the faulting module and offset, the thread, its native stack as module+offset, and the game's scene and the scenes it
  came through. A game calls `mp_crash_report::install(folder, "<name> v<version>")` once in its main, as soon as it
  knows its config folder.
  - Windows: a bad argument to the C runtime is reported too, `crash-<time>.dmp` is written beside the text (a minidump
    for WinDbg or Visual Studio with the release's .pdb, the game's RAM in it), and a box names both files. Without it a
    Windows build froze for a few seconds and closed with no word.
  - Linux and macOS: the same text goes to stderr, its `Crash:` line naming the signal, the address and the thread, and
    the game dies of the same signal. The offsets are for `addr2line` on the same build's program. The handlers are set
    as the program starts, so a crash before `install` is in stderr too.

  Nothing happens in a browser.
- `tools/gen_syms.py`: writes a game's `syms/` (the symbols N64Recomp reads) from its decompilation's ELF; the game's
  `tools/gen_syms.sh` runs it.

Anything else the games share comes here when a change needs it in more than one of them.

## How a game uses it

- `CMakeLists.txt` compiles `lib/mario-party-engine/src/process_threads.cpp`, `src/hud.cpp`, `src/wipe.cpp`,
  `src/aspect_ratio.cpp` (which `src/hud.cpp` asks the picture's width), `src/board_options.cpp`, `src/model_ids.cpp`,
  `src/character_models.cpp` (a game that draws the high detail models),
  `src/window_text.cpp` (a game whose patches hide a message box's text),
  `src/model_textures.cpp`, `src/input_lag.cpp`, `src/console_grain.cpp`, `src/texture_filter.cpp`,
  `src/background_colors.cpp`, `src/background_tiles.cpp`, `src/default_controls.cpp`,
  `src/fast_forward.cpp`, `src/launcher_background.cpp`,
  `src/launcher_rom.cpp` (a game whose `recomplauncher.json` passes the ROM) and `src/crash_report.cpp` into
  the game, with RT64's `include/` on its path. Its `src/main/main.cpp` calls `mp_crash_report::install` with its
  config folder. The game's `src/game/config.cpp` adds the board's options to its
  General tab (`mp_board_options::add`) and Character Models after them (`mp_character_models::add`), then Message Box
  Text (`mp_window_text::add`) and Fast-Forward's three (`mp_fast_forward::add`), makes Nearest its Graphics tab's Texture
  Filtering default (`mp_texture_filter::default_nearest`) and adds Input Lag, Console Grain and Background Colors to that tab
  (`mp_input_lag::add`, `mp_console_grain::add`, `mp_background_colors::add`), calls `mp_default_controls::set` before
  it makes its Controls tab, and its `src/main/main.cpp` puts its launcher's picture, built in with file_to_c, behind the menu
  (`mp_launcher_background::set`).
- Background Colors: `us.toml` hooks the start of the decoder's tile function (`mp_background_tile_start`, with the
  pixels' address and the pixels a line) and of its functions that make a block's samples pixels
  (`mp_background_tile_block`, with the pixels' and samples' addresses and the block's rows). `patches/syms.ld` gives
  `recomp_background_colors` an address, and the patch that draws the tiles hands `board_back_colors` a function that
  calls it and draws each tile with `board_back_tile_around`. A patch that turns a tile gray in place calls
  `recomp_background_gray` before and after.
- Fast-Forward: `CMakeLists.txt` sets `RECOMPINPUT_FAST_FORWARD` ON before RecompFrontend, and `src/main/main.cpp` gives
  the runtime `mp_fast_forward::retrace` as its `vi_callback` and passes the samples it queues through
  `mp_fast_forward::scale_sound`. `us.toml` hooks the sound thread's loop where it tests the message it took (1, a
  retrace): when `mp_fast_forward_sound_due` says no, the message becomes 0, which the loop passes over. Another hook,
  at the start of the sound library's fade function, gives its length through `mp_fast_forward_fade_frames`.
- Rewind and Save States: `CMakeLists.txt` sets `RECOMPINPUT_REWIND` ON before RecompFrontend except on the web, and
  compiles `src/rewind.cpp` and `src/process_rewind.cpp`. `src/game/config.cpp` adds the option (`mp_rewind::add`), and
  `src/main/main.cpp` calls `mp_rewind::init` after the config is loaded and plays silence while `mp_rewind::rewinding()`.
- `patches/Makefile` compiles `lib/mario-party-engine/patches/*.c` with the game's own patches, against the game's
  decompilation's headers, its `patches/patches.h` and RT64's `include/` (the extended GBI the camera and background
  draw with).
- The game's `patches/engine_names.h` includes the decompilation's headers the patches need, declares what they leave
  out, and names what the engine's patches use:

  | Name               | What it is                       | Mario Party         | Mario Party 2         | Mario Party 3            |
  |--------------------|----------------------------------|---------------------|-----------------------|--------------------------|
  | `PRC_SYS_INIT`     | the scheduler's init             | `HuPrcInit`         | `HuPrcInit`           | `HuPrcSysInit`           |
  | `PRC_CHILD_WAIT`   | a process waits for its children | `HuPrcChildWatch`   | `HuPrcChildWatch`     | `HuPrcChildWait`         |
  | `PRC_END`          | a process ends itself            | `HuPrcEnd`          | `HuPrcEnd`            | `HuPrcExit`              |
  | `PRC_UNLINK`       | takes a process off the list     | `HuUnlinkPrc`       | `HuUnlinkPrc`         | `UnlinkProcess_0004F7C8` |
  | `PRC_HEAP_FREE`    | frees an ended process's heap    | `HuMemDirectFree`   | `HuMemMemoryFreePerm` | `HuMemMemoryFreePerm`    |
  | `PRC_TOP`          | the list's first process         | `processtop`        | `processtop`          | `top_process`            |
  | `PRC_CURRENT`      | the process running              | `processcur`        | `processcur`          | `current_process`        |
  | `PRC_COUNT`        | how many are on the list         | `processcnt`        | `processcnt`          | `process_count`          |
  | `PRC_SLEEP_LOC`    | where one last slept (optional)  |                     |                       | `sPrcSleepLoc`           |
  | `PAD_INIT`         | the controllers' setup           | `func_800138DC`     | `func_800169AC_175AC` | `InitController`         |
  | `PAD_INIT_SI`      | its request, finding them        | `func_80013770`     | `func_80016840_17440` | `_InitController`        |
  | `PAD_REQUEST`      | hands the SI thread a function   | `RequestSIFunction` | `func_8007EE0C_7FA0C` | `RequestSIFunction`      |
  | `PAD_REQUEST_T`    | the request it takes             | `unkMesg`           | `unkfunc_8007EE0C`    | `unkMesg`                |
  | `PAD_AUTO_READ`    | starts the reads at each retrace | `func_80014174`     | `func_80017244_17E44` | `SetAutoReadController`  |
  | `PAD_AUTO_READING` | whether they are started         | `D_800D12CC`        | `D_800D819C_D8D9C`    | `D_800ABF9C_main`        |
  | `PAD_STICK_LIMIT`  | the sticks' limits               | `func_80013AEC`     | `func_80016BBC_177BC` | `SetStickValueLimit`     |
  | `PAD_LOCK`         | the lock the reads take          | `D_800D12D0`        | `D_800D81A0_D8DA0`    | `D_800ABFA0_main`        |
  | `PAD_LOCK_MESG`    | its message                      | `D_800D12E8`        | `D_800D81B8_D8DB8`    | `D_800ABFB8_main`        |
  | `PAD_CONTROLLERS`  | how many controllers there are   | `D_800F3778`        | `gNumOfControllers`   | `gNumOfControllers`      |
  | `GFX_TASK_SEND`    | sends a task (optional)          |                     |                       | `func_8000EF64_main`     |
  | `GFX_TASK_NEXT`    | the ring's next message for it   |                     |                       | `func_8000EF10_main`     |
  | `GFX_TASK_QUEUE`   | the swap-chain thread's queue    |                     |                       | `gSwapChainMesgQueue`    |
  | `GFX_TASK_COUNT`   | how many messages are in it      |                     |                       | `gSwapChainMesgTotal`    |
  | `GFX_TASK_3D`      | a 3D microcode's index (macro)   |                     |                       | `(u) <= 2`               |
  | `GFX_TASK_NEAR_CLIP` | whether one clips at near      |                     |                       | `(u) == 0`               |
  | `SOUND_END`        | ends the sound (optional)        | `func_800130A4`     | `func_80016190_16D90` | `func_8000870C_main`     |
  | `SOUND_THREAD`     | the sound thread                 | `D_800D0B30`        | `D_800D7920_D8520`    | `D_800AB7F0_main`        |
  | `SOUND_DONE`       | the queue its tasks are answered on | `D_800D0D18`     | `D_800D7B08_D8708`    | `D_800AB9D8_main`        |
  | `SOUND_SYNTH`      | its synthesizer (`ALGlobals`)    | `D_800D0D50`        | `D_800D7B40_D8740`    | `D_800ABA10_main`        |
  | `SOUND_SYNTH_CLOSE` | closes it (`alClose`)           | `alClose`           | `func_8009EAEC_9F6EC` | `func_8006B764_main`     |
  | `SOUND_RETRACES`   | takes the sound on or off the retraces | `func_8001365C` | `func_80016734_17334` | `func_80008CC0_main`     |
  | `SOUND_SCHEDULER`  | where the sound's setup has the scheduler | `0x7C`     | `0x64`                | `0x64`                   |
  | `WINDOW_TEXT_WINDOWS` | message boxes' slots (optional) | `14`              | `14`                  | `WINDOWS_MAX`            |
  | `WINDOW_TEXT_READY`  | whether the box array is there   | `D_800C5DF1`        | `D_800CD850_CE450`    | `D_800CC69C_main != NULL` |
  | `WINDOW_TEXT_LIVE(i)` | slot i is a box in use          | its `+0x36` != -1   | its `+0x5E` != -1     | `unk5E != -1`            |
  | `WINDOW_TEXT_GROUP(i)` | slot i's sprite group          | `unk_44`            | its `+0x6C`           | `unk_6C`                 |
  | `WINDOW_TEXT_FIRST`, `_LAST` | the text's members      | `1`, `10`           | `1`, `1`              | `1`, `1`                 |
  | `WINDOW_TEXT_ATTR(g, m)` | a sprite's attributes        | its `+0x48`         | its `+0x5C`           | `unk_5C`                 |
  | `WINDOW_TEXT_HEIGHT(g, m)` | a sprite's height scale    | its `+0x18`         | its `+0x54`           | `unk_54`                 |
  | `WINDOW_TEXT_SHOW(g, m)` | shows a sprite               | `func_80067480`     | `SprAttrReset`        | `HuSprAttrReset`         |
  | `WINDOW_TEXT_HIDE(g, m)` | hides a sprite               | `func_800674BC`     | `SprAttrSet`          | `HuSprAttrSet`           |

  `HuPrcCall`, `HuPrcSleep`, `HuPrcTerminate`, `HuPrcCurrentGet`, `Process` and its fields, and the `EXEC_PROCESS_*`
  values have the same names in every game.
- The game's `patches/syms.ld` has the natives (`docs/processes.md`, and `src/hud.cpp`'s `recomp_hud_widest` and, for a game
  whose minigame draws a picture in front of its scene, `recomp_hud_front_pictures`, and for one that hides a message
  box's text, `src/window_text.cpp`'s `recomp_window_text_clean`), and its
  `patches/survey.c` a `survey_tick`, which the scheduler calls once a frame.
- The game's `us.toml` hooks the sprite manager (with each sprite's width and place on the screen, from its own layout
  of a sprite, and the frame's display list it draws into), its board's panels, its message module's letters, a minigame's corner HUD and Bobsled Run's bar for `src/hud.cpp`, and
  the wipe module and the end of a frame's last display list for `src/wipe.cpp` (their headers say which functions),
  and where a walk and the map's view take their pace, for `src/board_options.cpp`, and the model walk, its queue and
  the queue's draw for `src/model_ids.cpp` (its header says where), where the model engine finds the texels a
  textured part loads for `src/model_textures.cpp`, and a minigame's table of effects where it
  draws one (Mario Party 1's Coin Block Bash), and where a minigame draws parts again (Crane Game's claw shadow),
  and where the game has set up a scene's frame display lists, for `patches/display_lists.c`.

## Changing it

A change is a commit to `main`, pushed as a fast-forward: the games pin its commits. A change reaches a game when the
game's `lib/mario-party-engine` moves onto it, by a pull request there that builds the game's page and plays it, so a
change that every game needs moves all three.

This repo's CI builds the three games with `lib/mario-party-engine` at the commit under test, by calling each game's
own CI on that game's `main` (Windows and Linux, everything but the code generated from the ROM, no link). A change
that needs a game's change too stays red here until the game's change is on its `main`.

## License

GPL-3.0, as the recompilations it serves.
