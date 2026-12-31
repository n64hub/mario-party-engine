// A 3D model's parts paired with their own between the game's frames: each part's matrix tagged with an ID of its
// model and its part (gEXMatrixGroup), so RT64 interpolates it from the matrix the same part had in the frame before.
//
// RT64 draws frames between the game's at the display's rate by interpolating matrices, and with no tags in a game's
// display lists it guesses which matrix of the frame before each one is: of the draws that look alike (the same
// combiner, render modes and triangle count) it pairs the matrices nearest each other first. Hudson's engine draws a
// model's every part (a node of its hierarchy: a head, a body, a hand) through a matrix of its own, and the characters'
// parts look alike, so a part could be paired with another character's: in Mario Party 3's opening, while Lakitu brings
// the toy box down, a frame between the game's drew Yoshi's head on Peach and Wario's on Donkey Kong, and the
// characters flickered. Tagged, a part is paired by its ID alone, before RT64 guesses for what is left untagged.
//
// The engine walks its models (up to 128, each a slot in its table) once a frame for each camera (up to 6: a screen
// split between players has one a player), each part's matrix into a queue, then draws the queue sorted by depth, a
// gSPMatrix (a load into the modelview) before each part's display list. A game's hooks (its us.toml) call these
// natives, since that code is the decompilations' asm:
// - mp_model_slot before the walk of a model's parts, with the camera, the model's slot and its data (what it draws),
//   and mp_model_slot_end after it. A slot whose data changed holds another model: its parts' IDs change with it, so
//   the new model's parts aren't paired with the old one's. The camera is in the ID too, as each camera draws the same
//   parts at a matrix of its own.
//   But a game loads a model again, a copy of it at another address, and draws it on from where the old one was:
//   Mario Party 1's Skateboard Scamper does so for each racer as the intro's camera pans along the track, a few frames
//   apart, and with IDs of their own, a racer's parts went unpaired for a frame, drawn in the frame between at the new
//   frame's matrix with the camera partway: the racer jumped ahead and back, and Yoshi's shoe sank into the board
//   (n64hub/mario-party-recomp#280). So a slot whose data changed keeps the IDs it had where its walk queued the same
//   parts as its last walk with the old data (as many, of the same numbers), and its first part drawn goes on from
//   that part of the frame before, as a copy's number is kept: within a fiftieth of its distance from the eye of
//   where its step goes on to, and turned under 75 degrees, the same side out. Another model put in the slot keeps
//   none of the old one's parts, or stands elsewhere.
//   And slots that draw the same data are told apart by where their parts are, not by the slot: Mario Party 3's Vine
//   With Me draws each camera's vines (a top and the segments hanging from it) through 23 slots of one data, the vines
//   450 units apart and scrolling 20 a frame, and each time one goes out past the left every slot takes the place of
//   the vine after its own, the last a new vine's. With the slot's IDs every segment was paired with the one 450 units
//   along, and the frames between drew the vines split and their segments floating across the gaps
//   (n64hub/mario-party-3-recomp#287). So a slot's parts are drawn as the model, of the slots of its data and camera,
//   whose first part the frame before lies within a fiftieth of its distance from the eye of where its first part's
//   step goes on to: its own last one where that holds, another slot's where it took that one's place, and one no slot
//   had (a generation on) where its own was taken or it leapt away. Of the segments of a run of the minigame at 120 Hz,
//   203 (v0.2.59) and 252 (v0.2.62) were paired with one a tenth of the screen's width away or more, and none since.
//   Where it was the frame before counts as its way too, as for a copy's number: a slot that took another's model
//   took its step from the other's part, as long as they lie apart, and Mario Party 3's Awful Tower, its blocks
//   falling side by side a slot each, had two of them trade models every game frame for half a second, one of them
//   paired with nothing (n64hub/mario-party-3-recomp#387).
//   Nor does a slot keep or take a model that another slot of its data, queued for the same draw and still to be drawn,
//   goes on from far more closely, by the matrix its game says. As the camera pans down that tower's blocks at the
//   start, 150 units apart in columns and 12000 from the eye, a block that comes into view or goes out of it moves all
//   after it a slot along, and one slot's block then lies within a fiftieth of its neighbour's place: it kept the
//   neighbour's model or took it, and the neighbour, drawn after it, had a new one or another neighbour's. The blocks
//   so paired with nothing were put at their new places in the frame between and stood still in the next, two steps of
//   the pan in one (n64hub/mario-party-trinity-recomp#833).
//   A slot leapt away where its first part lies off its way by a twentieth of its distance from the eye more than its
//   step of the frame before was long, and only where that part had a step. Mario Party 1's Desert Dash, a team over
//   the finish line, swings its camera round the line, the sand's near parts moving up to three tenths of their
//   distance a frame, speeding up and stopping at once. Off its way by a twentieth alone, the sand's slots leapt away
//   in most frames of the swing, and the new model's parts, with no step in the frame after, leapt again, a new model
//   each frame: none was paired with the frame before's, so the frames between drew the sand at the new frame's place
//   and the line, drawn at its own, went under it and came back (n64hub/mario-party-recomp#378). At 1280x720 with 120
//   frames a second shown, the line was gone from 36 frames of the swing (v0.2.74), and from 2 since, at its first
//   frame: the camera sets off from rest there, the sand's step of the frame before too short to tell it from a leap.
//   So a slot whose first part went with its camera keeps its model, however far off its way that part lies: where a
//   part of another slot, queued for the same draw, turned that part's place off it as it turned itself, to within a
//   hundredth of how far apart they are and a quarter of its step. A slot whose data another slot holds too is no
//   witness to that, as the vines all move on together, each to the next one's place. With it, the line is gone from
//   none of the swing's frames, its first two included. Mario Party 1's Bash 'n' Cash, its camera easing to the end of
//   its orbit round the player in the Bowser suit, pulls back from there at once: every slot's first part lay 0.06 to
//   0.28 of its distance from the eye off its way, after a step of 0.004 to 0.015, and the room's two matrices, whose
//   data is loaded again beside the old, were each drawn as a new model, in that frame and in the second after it. The
//   frames between held the room, and with it 166 of the 218 tiles of the picture that moved, while the players went on
//   (n64hub/mario-party-recomp#380). At 1280x720 with 120 frames a second shown, the frames shown in that game frame
//   changed the picture by 47.1 and 3.1 on the mean, and since, with the suit's and its head's parts drawn partway too
//   (below), by 36.9, 25.9 and 26.0.
//   And slots of other data can look alike and trade places too: Mario Party 3's Ridiculous Relay loads each kind of
//   enemy of its upper screen as a few models of one part, each at data of its own, and draws the first enemy on the
//   screen through the first of them, the second through the second. So as the enemy furthest left goes out, each one
//   after it is drawn through the slot before its own: paired by the slot, a Bullet Bill whose slot had last drawn the
//   one gone, 0.42 of its distance from the eye away, was put at its new place, so it stood still in the frame between
//   while all else went halfway, 6 or 7 times a race (n64hub/mario-party-3-recomp#467). So where no slot of its data
//   had the model its first part goes on from, a slot's parts are drawn as that of one that looks alike, its last walk
//   having queued as many parts of the same numbers, where that slot left it: it queued nothing for this draw, or, by
//   the matrix its game says (mp_model_queued_at or mp_model_queued_matrix), its same part elsewhere. A slot leaves its
//   own so to one that looks alike and goes on from it, and doesn't take it back from one that still goes on with it.
//   A slot that drew nothing in the frame before may draw a new model beside one just gone (Mario Party 1's puffs of
//   dust, each some 20 units from the last), so it takes one over only where it lies off that one's way by less than
//   its step was long: a model of other data in a moving one's place (Mario Party 1's bomb as it changes) does.
//   Only their matrices are paired, not their vertices, so two that look alike to the walk and not to the eye can't mix.
//   A game or a patch that moves a model from one place to another with nothing between says so, with the model's slot,
//   before the model is drawn at its new place: recomp_model_leapt, a native the patches call, or mp_model_leapt in a
//   hook. Its parts are drawn as a model neither frame drew, however short the way. A cursor that hops between things
//   that stand side by side goes no farther than a model that walks, so its place alone can't tell: Mario Party's
//   Wario's Battle Canyon has its cannons' target hop over the spaces, and Mario Party Trinity's, drawn in the frames
//   between halfway along each hop, stood over no space.
// - mp_model_queued where a part goes into the queue, with its place in the queue, its part number and its model: the
//   part is tagged with the model that is being walked. A part queued outside a model's walk (a minigame's own, a loose
//   part) is tagged with its own model, each numbered as it first comes, and the camera last set up (below), except in
//   a course's draw (below). So is one of another model queued in a walk (a model held at one of its parts, or a part
//   taken from another model), whose part number is that model's (below). And mp_model_queued_at after it, with the
//   same place and the part's matrix, which tells which way the camera went before the queue's first part is drawn
//   (above), and how a model's part numbers were dealt on along it (below); or mp_model_queued_matrix, which tells only
//   the deal, which slots that look alike traded places (above), and how a camera's or a model's parts moved as one
//   (below), for a game whose slots going with their camera it hasn't been measured to tell (Mario Party 2 and 3).
//   A model's hierarchy can name one part at several of its nodes, each
//   drawn at a matrix of its own: Mario Party 1's Coin Block Bash draws the coins that burst from a block as 7 copies
//   of one part, the coin bags as 3 and a model of its field up to 9, 5 to 19 copies a frame in all. Under one ID, a
//   frame held several matrices for RT64 to pair with the frame before's, and a copy was drawn in the frames between
//   partway to another copy's matrix. So each copy has an ID of its own, which holds its number: that of the copy of
//   its part the frame before that lies nearest where that copy's step of the frame before goes on to (mp_model_push),
//   or one no copy had. Not the how-manyth it is in the walk: when a block breaks, the walk leaves its copy out, and the
//   copies after it took each the number of the one before, so the blocks left were each drawn in the frame between
//   halfway to the next one's place. A copy takes another's number within a fiftieth of its distance from the eye of
//   where that one's step goes on to, or within a quarter of it of where one first drawn the frame before was (the
//   blocks fly in from the eye at the start, a tenth of their distance a frame), so a copy that comes into the walk
//   ahead of one at rest, a block's length away, gets a number of its own, and isn't interpolated. Where its camera's
//   view is known for the frame (its game's patch set the camera up once since the frame before, below), a copy's place
//   and step are taken in the world, not in its camera's view, and a copy also takes the number of one that stood just
//   where it stands, its step left out. Mario Party 2's hub, come back up the stairs from Mini-Game Land, sweeps its
//   camera round onto Toad at up to a quarter of the props' distance a frame, and its star trees' pots and its ropes'
//   posts are each copies of one part: in the view, 7 to 25 copies a frame of the sweep lost their numbers or took
//   another's, so a pot was drawn in the frames between partway to another's place, on the carpet, and its tree's top,
//   drawn once, went on without it. And a row of copies at rest, one spacing apart, that each took its neighbour's
//   number once, did so every frame after, its step of the frame before a spacing: the posts and ropes jumped sideways
//   with the camera still, and the star rug's eyes, two copies of one part, merged and split
//   (n64hub/mario-party-2-recomp#207). Matched in the world, the sweep's 3 to 25 a frame came to its first two frames
//   and one other, and the 3 a frame at rest to none in 300 frames. And where its walk queued as many copies as the
//   frame before drew, a copy takes, within that reach, the number the copy its walk queued at its rank had then,
//   before a nearer one's: a walk queues a model's copies in its hierarchy's order, so as many is most often the same
//   nodes, and where one leaves the walk the copies are numbered by where they lie, as above. Mario Party 3's Snowball
//   Summit draws the ring of snow at each rolling ball's foot as 6 copies of one part a few pixels apart, and a ball
//   rolling at the camera moves its ring 16 to 18 of a 1280-pixel frame's pixels a frame, further than the copies lie
//   apart: the nearest, the copies took each other's numbers, so the frames between drew each piece partway to
//   another's place and the ring changed its shape each frame (n64hub/mario-party-3-recomp#293). Of a race's rings at
//   120 Hz, a piece moved half its size or more off its ring's move in 83 game frames (v0.2.67, 189 pieces), and in 2
//   (4 pieces) since. A part drawn once,
//   as it was the frame before, keeps the number it had then (its step taken from it either way) unless it moved a
//   tenth of its distance from the eye both from where it was and from where its step of the frame before goes on to,
//   and its distance from the eye changed by a hundredth or more (a block that breaks and is put away far below). Not
//   from where it was alone: its origin is where it is in its camera's view, so a camera that flies moves every part,
//   and a near one a tenth of its distance a frame and more; nor where its distance is the same, as a camera that
//   turns about its eye keeps every part's (Mario Party 1's Option House turns 15 degrees a frame from Toad to the
//   door, a quarter of each part's distance); nor where it was first drawn the frame before, with no step to tell a
//   blink from (the Option House's first frames, the camera coming in through the door four tenths of a near part's
//   distance a frame). From v0.2.30 to v0.2.45, Mushroom Village's camera flying into the Option House gave up to 13%
//   of the triangles of a second of the flight new numbers, and its turn inside 28%, a frame here and there or every
//   frame of the turn (a part that got a new number went on to take the several copies' way, and took another every
//   frame), each such part drawn at the new frame's place in the frames between: the picture stepping at the game's
//   30 frames a second on a 120 Hz screen (n64hub/mario-party-recomp#272). Nor where its camera flew: a camera that
//   sets off from rest moves its near parts a tenth of their distance and more in its first frame, with no step of the
//   frame before to tell that from a blink. So a part that seemed to blink keeps its number all the same, and is drawn
//   at its own matrix only where most of its camera's parts didn't fly, each moving under a fortieth of its distance
//   from the eye since the frame before (mp_model_push, its parts tagged before it rewritten as that count tips). Mario
//   Party 3's Hey, Batter, Batter! opens with its camera sweeping onto the batter, then panning and zooming onto Baby
//   Bowser, then pulling back, each from rest at 3 to 20% of its 59 parts' distance a frame: in the first frame of
//   each, 6, 47 and 37 of them got new numbers, drawn at the new frame's place in the frames between, and there the
//   picture held for a frame, all of it or the clouds and the ground apart (n64hub/mario-party-3-recomp#231). At
//   1280x720 with 60 frames a second shown, the pan's start held the whole moving picture (113 of 113 tiles at the new
//   frame) and the pullback's 54 of its 152; at 640x360, of 40-pixel tiles, the pan's held 46 of 46. Kept and drawn
//   between, in three runs at 640x360, the sweep's start drew 51 of 51 and 53 of 54 moving tiles partway, the pan's 44
//   of 46 (the other two a flag and a line that barely change) and the pullback's 51 of 51, the in-between 0.48 to 0.57
//   of the way by the whole picture. Past 32 copies, a part is left untagged.
//   A model's parts are paired by their part numbers, one whose ID was drawn in the frame already as a number of its
//   copies neither frame drew (went_on_id), but not where the game dealt the numbers on along the model, each part
//   numbered as the one a few along it was: a part more than a fiftieth of its distance from the eye off its own way
//   goes on by that deal.
//   Mario Party 3's Thwomp Pull draws each of its three ropes, from a Thwomp to the knot the player holds, as 5 parts
//   of one model, and in about half its frames numbers them from another of the 5 on, 1 to 4 along. As a pull lurches
//   the ropes (about every 1.15 s), their parts, about 900 units from the eye, step 18 to 31 units, past a fiftieth:
//   paired by their numbers, the frame between drew each rope dashed, its parts each partway to another's place
//   (n64hub/mario-party-3-recomp#476). So where a model's parts are the one run of numbers from 0 (2 to 64 of them,
//   one copy each) in the frame before and in the queue now, at the matrices its game says
//   (mp_model_queued_at or mp_model_queued_matrix), the turn of its numbers that brings the queued parts nearest where
//   the frame before drew them is found, once a frame for the model; where a turn other than none brings each within a
//   tenth of its distance from the eye of that place, and all of them under half as far in all as none does, each part
//   goes on as the number it was dealt from (dealt_on). On a plan of it (16:9, 1920x1080, dumped at 533x300, 15 s), the
//   left half's ropes stood in 5 or 6 pieces of their colour in each game frame, and in 12 in the frame between at each
//   pull by their numbers; dealt on, 5 or 6 as their neighbours.
//   Where none leaves a part more than that tenth away, a turn need only bring them under two thirds as far: a pull's
//   first lurch moved the middle rope's parts 155.7 units in all by its deal and 273.7 by none. Just nearer won't do:
//   two parts of a model in Dorrie Dip lay 188.0 units off by a deal and 188.1 by none, and were no deal at all.
//   And a slot whose model was dealt on keeps that model, however far off its way its first part lies. Its first part
//   alone says which model a slot goes on as (above), and the ropes of a side start at one knot: dealt on, a rope's
//   first part lay where another rope's had, so the rope took that one's model, and that one a new model, its parts
//   paired with another rope's or with nothing. At a pull the frame between drew the middle rope in crooked bits, or a
//   gap in the left one. At 640x360, 60 frames a second shown, the left half's ropes were in more pieces in the frame
//   between than in both game frames beside it at 24 lurches of a play, and at none since.
//   Nor is a part off its own way where all move alike: the one turn and step that more of the camera's queued parts
//   made by their own numbers than stood still is found (camera_move), at the matrices its game says, and where it puts
//   a part is that part's way too.
//   Where no deal is found, a part keeps its number however far it went, and is never paired by where it lies: a camera
//   that slides, or a character that jumps or takes another pose, takes a part in a frame as far as another part of its
//   model lay. Paired so, Mario Party 3's Party Mode hub stood still and leapt by turns as it slid, and
//   Mario Party 2's Toad and Mario Party 1's characters came apart as they jumped (n64hub/mario-party-trinity-recomp#334).
//   Kept from models that went as one, it still chose wrong each of the 6 times it chose in two plays of Mario Party 2's
//   Western Land, a foot going on as a hand as a player took another pose, and never once in a play of Thwomp Pull, the
//   ropes it was made for, which their deals pair.
// - mp_model_course as a course's draw starts, with the camera, and mp_model_course_end as it returns. A minigame
//   whose ground is a course of cells (Mario Party 1's Bobsled Run, its walls and track in six models of about a
//   hundred parts) has the engine draw the cells near each camera's view before the models' walk, each part through one
//   matrix for the whole course, the camera's. Untagged, RT64 paired those parts by its guess, and their bricks all
//   look alike: a part was paired with one of the other camera's or its neighbour's as cells came into view, and in
//   the frames between a wall came apart at its seams, a dark gap where it had stood. A course's part is tagged with
//   its camera, the matrix it is drawn through, its model (each model the draw queues numbered as it first comes)
//   and its part, not numbered as a copy. Bobsled Run draws both views' cells with camera 0, each view through its own
//   matrix: tagged with the camera alone, a part both views drew had one ID twice in a frame, and the second view's
//   went untagged. A matrix (the same sixteen words, up to 7 of them a camera in a frame) is numbered as the camera's
//   matrix of the frame before nearest it, not by the order the frame drew them in. The parts through one matrix don't
//   share one ID: RT64 pairs an ID's uses with those of the frame before in the order they come, so where a frame drew
//   one more part than the one before, the last part drawn went unpaired, drawn at the new frame's matrix, and past the
//   finish line that was a whole wall, out of place in the frames between. A cell coming into view has an ID the frame
//   before never drew, and RT64 draws a transform it can't pair at the new frame's matrix in every frame between: a
//   dark gap where the cell's edge comes. So a course's part new to the frame, drawn right after a part of its camera
//   through the same sixteen words with nothing between, has its own gSPMatrix (a modelview load, no push) made no-ops:
//   RT64 makes no transform for it, and it goes between the frames with the part before it, whose matrix it is. Its ID
//   is then loaded before the next part's tag, in that frame: its group, that matrix again, one vertex and the pop, a
//   transform that draws nothing, so the frame after pairs the cell as itself. And a cell going out of view went out of
//   the frames between too: the draw leaves out a cell its camera no longer sees, and RT64 draws nothing of an ID the
//   new frame doesn't draw, while the frames between still look from partway back, where the cell showed, so the sky
//   showed where it stood until the game's next frame. So a game's hook tells each cell its course's draw queues
//   (mp_model_course_cell, with its model, its part, its matrix and the one its queue sorts it by), and as the draw
//   ends queues again, through the game's own queue, each cell the same draw (a camera's draws told apart by their
//   order) queued in the frame before and left out now, of a model it still queued a cell of (mp_model_course_left):
//   drawn in the game's own state, at this frame's matrix, with its ID of the frame before, it moves with the course
//   between the frames, for that one frame. At 1280x720 and 120 Hz, over a Bobsled Run race (47.8 to 130 s of a
//   dump), the three frames between where a wall's cell went out of view at the top left (8,639, 5,292 and 8,602
//   dark-gap pixels: luma under 90 and 48 under both frames either side) had under 25 at the same race time, the
//   frames of 1,000 or more went from 6 to 4 and all dark-gap pixels from 153,482 to 129,183, over 9,687 frames kept
//   where the dump before kept 8,475 (frames of 200 or more: 149 and 155). A second pair, whose races (they differ
//   run to run) had no cell go out between two frames, came out even: 127,682 and 127,923, 3 and 3 of 1,000 or more,
//   145 and 146 of 200 or more. A course's part is never one thing with another model's part at
//   its place (below): a cell coming into view doesn't draw the course at its own matrix with it.
// - mp_model_push just before the part's gSPMatrix, with the list's next command, its place in the queue, its matrix,
//   the frame's number and the list's start and size: the tag (a gEXEnable and the group, pushed, G_EX_PUSH) at the
//   list's next command, which it returns after itself. RT64 reads extended commands only after a gEXEnable, and
//   forgets it at each gDPFullSync, which the draw sends between its layers when it splits them into tasks of their
//   own, so each tag sends one. mp_model_pop after the part's display list, with the list's next-command pointer: the
//   tag popped. An untagged part gets a group of its camera and model (below), or nothing where its camera isn't known
//   (a loose part's too),
//   and nothing is pushed near the end of the list (below), or for a course's part whose ID was already drawn in the
//   frame (a part queued twice): it would read as new and its first as gone.
// - mp_model_again just before a gSPMatrix that draws a part again at its matrix of the queue, after it was drawn there
//   (pushed) in the frame, with what mp_model_push has: its draw again tagged as that part, in an ID of its own (the part's
//   with the top bit set) that is interpolated as the part is, and rewritten with the part's. mp_model_again_pop after
//   that draw's display list, with the list's next command: the tag popped, and the command after. Mario Party 1's
//   Crane Game draws the claw's shadow on what lies under it as each of those parts again, a decal (drawn only where it
//   lies on what was drawn there, at its depth), with the shadow's texture on it. Untagged, RT64 paired those draws by
//   itself, and a frame between drew a part's shadow at another matrix than the part's, off it, so the decal drew
//   nothing there: the shadow on a character under the claw was gone for a frame now and then. Each is drawn
//   as a test of depth instead of a decal (shadow_tested, below).
//
// The part is interpolated as RT64 interpolates a matrix it pairs by itself (decomposed, each component its own
// choice), except where its matrix collapses what it draws (a zero determinant: a game hides a part by scaling it to 0)
// or mirrors it, and didn't in the frame before, or the other way round: there it is drawn at its own matrix, as RT64
// doesn't pair those (N64Recomp-browser's RT64_SKIP_COLLAPSED_MATCHES), so a part that comes back from 0 isn't drawn
// growing from nothing over the frames between. So is a part turned more than 75 degrees since the frame before: RT64
// turns it the short way, and that far in one frame is a game putting it somewhere else, not a turn. Mario Party 3's
// party setup spins a star drawn as two models at one place, its front and its back half a turn from it, at most 51
// degrees a frame; to start a spin again it puts the front at -51 degrees and the back, which was at 0, at 129, and the
// back turned the short way, 64 degrees, stood across the front in the frame between, the BONUS sign on its face
// showing. Mario Party 1's dice, rolled to pick the turns' order, show another face each frame, a quarter or half turn,
// and the frames between drew them halfway, two faces at once. The parts of Mario Party 1's opening, menus and first
// board turn under 60 degrees a frame but for 124 of 268,000, and those (the dice) 80 degrees or more.
//
// A matrix that collapses only one way, onto a plane (two of its rows still span one), still draws something: flat.
// Flat in the frame before too, the part is interpolated, which RT64, as it can't decompose such a matrix, does
// element by element. As Mario Party 2's Sneak 'n' Snore ends, it draws the light through each doorway in, shrinking
// its beam's depth to 0 over 10 frames, and the flat beam stays in its doorway through the camera's moves to the
// winner: drawn at its own matrix every frame, it stepped each game frame's move while the room around it went
// smoothly. A part flat in one frame and not in the other is still drawn at its own matrix, as RT64 doesn't pair those.
//
// But a turn that far which goes on with the part's turn of the frame before is a turn: about the same axis (within 30
// degrees, the axis as the camera sees it), the same way, where the turn before was 10 degrees or more and interpolated
// itself, and under 135 degrees (a half turn has no one way to go). In Mario Party 3's opening, as the characters run
// to the Millennium Star, a foot swings through 77 to 85 degrees in one frame of each step, after 33 to 65 the frame
// before and 54 after, and drawn at its own matrix it stood still for the frame between and then stepped. A die never
// goes on so, as it turns to its first face from rest and to each after from one it was put at, nor the setup star's
// back, from rest. But the setup's stars, put back to start a spin, may: one went 25.7 degrees, then 77.1 and 51.4, and
// the frame between drew it 38 degrees on and the card on its face at its own turn, the card twice. So a part that goes
// on so at the place of another model's part (as below) that turned 10 degrees or more too is still drawn at its own
// matrix, and the parts at its place with it: two models turning at one place are one thing the game put somewhere
// else, where a foot turns alone. A player's shadow is at the place of its foot, and doesn't turn: Wario's walk on the
// board turns a leg 77 to 105 degrees in 3 of its 11 frames, going on with its turn, 5 units from his shadow, and held
// for the shadow, all of him stood still for those frames and then stepped (n64hub/mario-party-trinity-recomp#312).
// But where the path bends, his body turns 18 to 48 degrees in the frame he sets off round it, and everything of his
// turns with it: his shadow, which held him again, and the leg, whose turn past 75 degrees was partly his body's, about
// an axis that no longer went on from the frame before's. So a limb's turn is what it turned against its body too (its
// model's first part, where that was drawn before it, in the frame before as well, and turned 75 degrees at most): it
// goes on with its turn where it does against its body, and the other model's part turned only where it turned 10
// degrees or more against that body. A die and the setup's stars are models of one part, with no body. How far it turned
// is told by the camera's view still: told against his body too, a body that turned 73 degrees was moved partway with
// his arms, his legs drawn at the new pose.
// A limb that starts a swing that far, or turns one back, doesn't go on with anything, and held for the frame between it
// left the figure in two poses: as the four players of Mario Party 3's board set off at Fast, 2 to 9 of a player's 13 to
// 16 parts turned 75 to 134 degrees, arms and legs, and were drawn at the new pose on a body drawn partway. So a limb
// of a figure is drawn partway with its body, wherever its swing came from, under 135 degrees as the camera sees it; its
// swing then counts as its turn, for the next frame to go on with. A figure is a model that moved a part against its
// body since it came: the part's direction from the body's origin, as the body sees it, came to be about 3 degrees or
// more from where it first stood. From there, not from the frame before: a player at rest breathes, a tenth of that a
// frame, and has to be known for a figure by the step that ends the rest, at its first limb. A propeller or a wheel,
// whose parts turn where they are, is none, and keeps to the rule above. Mario Party 1's characters, and some of Mario
// Party 2's, draw their first part last, so what their limbs do against it is known from the frame before, and a limb of
// theirs goes partway before the body comes; a body that then turned too far holds them all, as below. In Mario Party
// 1's Hot Bob-omb a thrower's arm turned 94 degrees in a frame, and was drawn at the new pose off a body partway there.
// Where that swing is the very step that ends their rest, they are known for a figure only as the body comes, the limb
// already held, and all of the figure is held with it for that one frame.
// Where one of a figure's limbs turned 135 degrees or more, which has no one way to go, or its body turned more than 75,
// the whole figure is drawn at the new pose, every part of it, wherever it stands: near the eye its far limbs are past
// the hundredth of their distance that draws one with another (below). But a limb that turned so in the frame before
// too spins, and holds only what is at its place.
// Nor does a figure's limb that goes on with its turn make one thing with another model's part at its place, put
// somewhere else: that is what its hand holds, and turns with it. In Mario Party 3's Swing 'n' Swipe the hand and the
// club in it turn 77 to 101 degrees in 3 frames of a swing, and were drawn at the new pose off an arm drawn partway.
// And a part that turned that far on its way only spun: it moved 5 units or more, to within a quarter of that step of
// where its step of the frame before goes on to. Its place is interpolated and its turn alone is its own, so it draws
// no other part at its own matrix (below). Mario Party 2's Give Me a Brake runs a train round its track 15,000 units
// from the eye, its parts 30 to 35 units a frame along, two of them spinning more than 75 degrees a frame at speed.
// Drawn at their own matrix, those two were put at the new frame's place in the frames between, and with them every
// part within a hundredth of their distance, 150 units: the whole engine and the cars behind it, which stood still for
// a frame between and then stepped while the track slid by under them (n64hub/mario-party-2-recomp#206). A die turned
// to another face, the setup's star and a foot that turns on the spot move under 5 units, and are drawn at their own
// matrix as before; so are the train's cars as they drop onto the track at a round's start, faster each frame, and its
// wheels as it stops.
//
// Nor is a part that blinks: moved a tenth of its distance from the eye or more in a frame, back to about its place
// of the frame before that (off it by at most a quarter of the move). Mario Party 1's Coin Block Bash blinks a player
// the hammer hit by putting them about 2,100 units off, near the eye and out of view, every other frame, each step as
// long as the one before, so RT64 didn't take it for a jump: the frames between drew the player halfway, by the
// field's near fence, and they seemed to warp. A player's every part blinks so, 0.4 of its distance or more, while the
// parts that go back and forth otherwise there (a coin bag bouncing, a part shaking) move under 0.05.
// It comes back to about its place, not to it: a player walks on and swings their limbs while they blink. Held to a
// hundredth of its distance from the eye, a walking player's parts were some of them past it in some frames, more of
// them on the way out, as the place out of view is near the eye. The frames between then drew the player whole by the
// near fence, or torn, the legs on the field and the head by the fence (n64hub/mario-party-trinity-recomp#359).
//
// Unless its camera carried it: most of the camera's parts flew in that frame (each moved a fortieth of its distance from
// the eye or more, those that seemed to blink back left out), and it went as a part of the camera that didn't seem to
// blink, to within a quarter of its step of where that part's matrix carries it. A camera that shakes moves its near
// parts a tenth of their distance and back, and its far ones less: the near ones were drawn at their place of the frame
// after, and the far ones halfway. Mario Party 1's Balloon Burst ends with its camera flying in on the winner and shaking
// 126 units along its sight, out in a game frame and back in the next. The room's origin is 681 to 807 units ahead of
// the eye (0.16 of it) and the sky's, another part, 1,213 to 1,339 (0.09), and in the back wall's window the sky stands 9
// units before the wall and 11 behind the window's stone frame: in the frame between the sky was 63 units nearer than
// the room, over the stone frame, as the camera came back from one end, and behind the wall, bricks in the window, as it
// came back from the other (n64hub/mario-party-trinity-recomp#995). A player who blinks goes as none of those that don't.
// The parts at the place of one that seemed to blink back are told the same way, whether or not they moved a tenth.
//
// Nor is a part that passed the eye in a frame: its origin went from in front of the eye to behind it, or the other way,
// as it moved 5 units or more. The frame between drew it about where the eye is, its near side over the whole view,
// where the game drew it before the eye and then past it. Mario Party 2's Bobsled Run has banks of mist on its course,
// a few models below and ahead of the eye that come 80 units nearer each frame and are put back far ahead once they
// pass it; each time a bank passed the eye from about 20 units in front of it to 60 behind, the frame between filled
// the lower player's view with white. Drawn at its place of the frame after, a part that passed the eye is out of the
// view in the frame between, as it is in the frame after.
// That is, a part that came at the eye: its step came nearer the eye than two and a half times how far it came along
// the line of sight in it. A part the camera goes by, off to the side of its way, crosses the eye's plane too, and
// drawn at its place of the frame after while the parts beside it are drawn partway, it stands apart from them. Mario
// Party 2's hub camera follows the player to Mini-Game Land moving sideways as much as forward, and in one frame the
// staircase's landing and the floor beside it (and every part at their place) crossed the eye's plane about 330 units
// below and beside it, coming 96 units along the line of sight in a step of 149: drawn at their place of the frame
// after, the frames between showed a white gap between the carpet, drawn partway, and the landing's bottom step
// (n64hub/mario-party-2-recomp#207). The mist banks pass 120 to 170 units below the eye, coming 80 to 105 units along
// the line of sight: at most 1.9 times it, where the hub's floor and stairs passed 3.2 times it or more. A few banks
// cross well off to the side, 2.7 to 3.8 times it, and drawn partway they stay out of the frames between's view. At
// 120 Hz the gap was 54 to 78 of the 86 columns of the landing's edge white in two or three frames between; with
// this none are, and Bobsled Run's races show no more white frames than with every crossing drawn at its own.
// But a part that came past the eye of its own, going with another model's part, is drawn partway: a step of its way
// (not a jump, as RT64 weighs one), its camera's eye moving less than half as far in that frame. The walk to Mario
// Party 2's Bobsled Run moves a tunnel past the players and the camera, both standing still: five segments, each a
// model of its own, end to end 2,000 units apart, coming 120 units a frame. A segment's origin is on its floor, 183
// units below and beside the eye, and as it passed the eye, drawn at its place of the frame after while the segment
// ahead of it was drawn partway, the frame between showed a black ring about 60 units wide between the two (three of
// the frames between in 24 seconds at 60 Hz; with this none are). Went with: in the other part's step into this frame
// (or into the frame before, where it isn't drawn in this one yet), this part's place off it turned as it did, to
// within a hundredth of how far apart they are, as the next segment's does. The walk's eye moved 0 to 0.23 times a
// segment's step as it passed (the camera was still swinging round for the first). The race's mist banks go with the
// course and with each other as well, but they come at the eye because it flies at them, 0.85 to 1.02 times their
// step, and every one is still drawn at its place of the frame after.
//
// And a part drawn at its own matrix (new, mirrored, turned far, blinking or past the eye) draws every other part at
// the same place (its origin within a hundredth of its distance from the eye, the same camera) at its own too, in that
// frame, those tagged before it (their group rewritten in the list) and after it: what the game draws as one thing in
// two models stays in one piece. The setup's star, turned face on, swaps its back for the BONUS dial, another model,
// put there at the front's turn plus half a turn; the dial was drawn at its own turn and the front between its two, 12
// degrees apart, and the frame between showed a second outline and the dial's pink rim.
// But a part new to a model drawn in the frame before is drawn at its own matrix alone: the model showed a part it
// hadn't (one come into view, or one it hid), and didn't go anywhere. Mario Party 3's Frigid Bridges draws each
// quarter's scenery as models whose parts are all at one place, and as a camera went along, a part coming into view
// drew the whole quarter's scenery at its own matrix with it: the quarter held still for the frames between and then
// stepped a game frame's move, about 160 times in a minute and a half of play at 120 frames a second.
// So is a part come back from 0 (its matrix collapsed what it drew in the frame before): the game showed a part it hid
// there, and a part of another model it comes back beside didn't go anywhere. Mario Party 3's Swinging with Sharks
// leaves a wake behind each shark, a ripple every 8 frames from a few models it takes in turn, each grown from 0 where
// the shark was 2 frames before, within a hundredth of its distance of the shark: the shark Baby Bowser rides, and
// Baby Bowser, were drawn at their own matrix with it: at 120 Hz (4 presents a frame) they moved 3.1 to 3.2 pixels of
// 640 on the first present and 0.04 to 0.2 on the other three, where they otherwise go 0.95 every present
// (n64hub/mario-party-3-recomp#415).
// And a model new in a frame (not drawn in the frame before) draws at their own matrix only the parts at its very place,
// within a thousandth of their distance from the eye: the setup's BONUS dial is put at the front's own place. Mario
// Party 2's Give Me a Brake draws the player at the brake lever, in the middle of the train's ring 15,000 units from
// the eye, as another model every 82 frames or so, and the train's root, which turns the train round the ring, is in
// the middle too, 62 units from the player's nearest part (17 for the nearest of the scenery's): drawn at its own matrix
// with the player, the whole train stood still for a frame between and then stepped, twice a round at 120 frames a
// second (n64hub/mario-party-2-recomp#206).
// And a place is never more than a fiftieth of the height the camera sees there (PLACE_OF_VIEW), where the game tells
// its lens (mp_model_lens, or mp_model_camera's projection): a hundredth of the distance is 1.9% of the height a 30
// degree lens sees and 19% of what a board's sees, which looks from 9,300 units away through 3 degrees. A character
// there is 20 units tall and four of them stand within 40, and a hundredth was 93. As the ? blocks paid coins, each
// coin, turned 100 to 170 degrees from its first pose in its second frame, and the arms of the player under it, back
// 139 degrees as their animation started again, drew all four players, their blocks and Baby Bowser at their own
// matrices with them: 61 parts of 116, two frames of every six. The coin is 17.7 units from its block, 3.6% of the
// height seen, so it is now held alone, and the player's own figure as a figure is. Mario Party 3's own boards draw
// theirs through 15 degrees from 1,950 units and did the same. A lens of 28 degrees or more is as it was.
//
// Nor is any part where its camera cut to another shot. A part's matrix holds the camera's view (the engine multiplies
// it in as it walks the model), so a part interpolated across a cut was drawn with the camera partway from one shot to
// the other, the picture swept for a frame: Mario Party 2's opening cuts from the side of the warp pipe to down its
// length, and from the block on the wall back to the pipe, without moving the viewport, where camera_view.c tells a cut.
// A game's patch calls mp_model_camera as it sets a camera up (its patches/syms.ld names the native), with its view and
// projection, and the camera cut where its view turned more than 45 degrees, or its eye jumped more than 8 of its near
// plane's distances and 4 times as far as it moved the frame before, as RT64 tells a cut of a camera with no group of a
// game's own (RT64_SKIP_CAMERA_CUTS, which can't see this one: the projection holds no view). Mario Party 2's two cuts
// jump 11.5 near planes after moving under 0.1, and its opening's camera otherwise moves at most 1.5 and turns at most
// 9 degrees a frame. A game whose patch doesn't call it keeps every camera's parts interpolated, as before. A picture
// drawn behind a camera's models that moves with it cuts where the camera does, and the camera where it does
// (mp_model_camera_backdrop): Mario Party 2's board map (board_back.c), which counts a zoom of up to 25% a frame a pan.
// As a player's turn opened, the game stepped the board's zoom 7.6% in one frame after a still one, the eye jumped far
// enough for a cut and the map's zoom didn't, and the frame between drew the spaces and characters at the new view on
// the map partway to it: the board moved about 10 px for a frame.
// A loose part (a minigame's own, queued outside a model's walk) is of the camera last set up, and so drawn at its own
// matrix where that camera cut too, as RT64 would otherwise pair it across the cut. Where a game's patch sets no camera
// up (Mario Party 1), it is of the camera whose models were walked last: Mario Party 1 walks a camera's models, has the
// minigame queue its own parts for that camera, and then draws the camera's queue (func_800247FC), so a part pushed
// is of the camera walked last (left without one, Mario Party 1's loose parts were left untagged). Mario Party 2's
// Filet Relay hands the fish on with a cut to the next penguin's camera, and the frame between drew the course swept
// from one shot to the other in that player's view. On the same run, the three handoffs' frames between scored 2.67,
// 0.46 and 1.50 for how unlike both their neighbours they were, and 0.37, 0.24 and 0.21 after.
// Its copies are numbered as a walked part's are (above), each its own ID. In a group of its camera and model alone,
// RT64 paired a loose part among that group's draws by its own guess, and that went wrong: Mario Party 1's Handcar
// Havoc draws each camera's track as a row of segments, each at its own matrix, and as the nearest went out behind
// the handcar, a frame between paired each far segment with the next nearer one's matrix of the frame before, and
// drew it partway down the track towards it, the brick pier under the track showing where it had stood
// (n64hub/mario-party-recomp#208). On the same run of the race (16:9, 640x360), 106 of its track's draws were paired
// with one of the frame before that stood elsewhere while a draw of the same texture had stood where it is, and 0
// after; 122 draws paired with one of another texture, and 0 after.
// A part of another model queued in a walk is tagged as a loose one is. Left untagged, in its camera's and its model's
// group (below), it was drawn by RT64's own rule on its steps, whatever its camera did, apart from the model that holds
// it. Mario Party 1's Bash 'n' Cash has the player in the Bowser suit, whose own head shows in the suit's mouth, a
// model held at a part of the suit's: as the camera pulled back from its orbit at once, the head was drawn at its new
// turn, its place partway, and its cap's middle went from 314 to 308 of the picture's 640 pixels across in the first
// frame shown and then 0.7 a frame, while the suit went evenly on (n64hub/mario-party-recomp#380). Since, it goes 314,
// 312.4, 311.1, 309.6 and 309.
// A part left untagged (one past its 32 copies) is drawn at its own matrix where its camera cut, in a group of no ID,
// and otherwise in a group of its camera and its model, an ID with RT64's own order (G_EX_ORDER_AUTO), which RT64 pairs
// as it pairs untagged draws but among that group's draws alone. Left with no group, RT64 paired untagged draws across
// cameras (loose parts too, before they were tagged):
// Mario Party 2's Handcar Havoc draws one course in each half of the screen, its segments (one model's parts, all at
// their camera's view) queued outside a model's walk, 13 to 18 of them a camera, and the same segment's mesh in both
// halves drew alike. A segment of one half paired with the other's was drawn between the two views, and the frame
// between showed a wall across the track, or the track gone below a line (n64hub/mario-party-2-recomp#113). On the
// same run of the race (1280x720 at 60 Hz), its frames between that were unlike both their neighbours had 482 blocks
// between them, and 338 after: the three worst (124, 21 and 15 blocks) were gone, and the rest were the same frames.
// A course whose draw a game marks (mp_model_course) has its parts tagged instead (above); Handcar Havoc's isn't.
// And where a camera turned, every part of it has its place interpolated outright. RT64 otherwise chooses
// (G_EX_COMPONENT_AUTO), and puts a part at its new place, not partway, where it moved 5 units or more in a frame and
// 10 times as far as in the frame before: it takes that for the game putting it somewhere else. A part's matrix holds
// the camera's view, so where the camera turns from rest every part moves as far as it is from the eye: the near ones
// moved under 5 and were drawn partway, the far ones put at the new place, and the frame between came apart. Mario
// Party 1's Mini-Game House turns from its red door to the Pot o' Skills or the Mini-Game table, and in the first frame
// between, the wall was drawn a tenth of the way and the door all of it, out of its archway, the white past the room's
// back showing beside it. A camera turned where most of its parts turned since the frame before (a quarter of a degree
// or more), as each part turns with it: the room's parts don't turn otherwise, nor do most of the characters'. Not a
// part alone, as one the game turns to face the camera never turns with it: Toad's crystal ball's glass was put at
// its new place while the ball inside it, which turns, was drawn partway. The parts of the camera already tagged in
// the frame have their group rewritten as the count tips one way or the other.
//
// And so where most of a camera's parts moved 5 units or more since the frame before, as where it moves. A place
// interpolated outright leaves RT64 no step of the frame before (rt64_rigid_body.cpp sets it to 0), so in the frame
// after, its place RT64's to choose again, a part that moved 5 units or more is put at its new place, as from rest.
// Mario Party 1's Mushroom Mix-Up opens with its camera moving and turning a little, every one of its 68 parts moving
// 37 units a frame and 13 to 38 of them turning: the count tipped under half and back from frame to frame, and in each
// frame it tipped under, the characters were put at their new place in the first frame between and their feet went
// into the mushroom they stand on (Yoshi's shoes went from 140-210 of a 1280x720 dump's pixels to 7-37 for 2 or 3
// frames between, four times in the camera's first second, at 144 Hz). Where most of its parts move that far without
// it (the characters running), their places are interpolated outright too, so one the game puts somewhere else among
// them is swept for a frame, as where the camera turned.
// But where a camera only moved, a part that jumped (by RT64's rule, below) and leapt is put at its new place: it moved
// a twentieth of its distance from the eye or more, and 10 times as far as in the frame before, or it moved a hundredth
// of that distance or more onto where another part of its camera stood in the frame before. Mario Party 3's Awful
// Tower scrolls each player's view up their tower as they climb, its blocks sliding 5 to 55 units a frame in the
// view, and the game swaps two blocks of one look in a frame (one went 1,060 units, 0.09 of its 12,000 from the
// eye) or moves one down its tower; interpolated outright, the frame between drew both halfway, a block hanging where
// none stands (n64hub/mario-party-3-recomp#223). Its camera's own motion moves no part by a twentieth of its distance,
// nor onto another's place (one whose origin is near the eye it may, and such a part goes with the others: below). On
// the same play of the minigame (16:9, 640x360, 82 s), 8 frames between were unlike both
// their neighbours, 2 of them in the climb with blocks out of place in two towers; after, 3, none in the climb (one as
// the towers are dealt out before it starts, and two of the wipe at its end, as before). Where the camera turned, a
// part that leapt is still interpolated outright, as a turn moves far parts as far; but not one that leapt 0.8 of its
// distance from the eye or more. A turn moves a part at most 0.77 of that distance before it turns 45 degrees, where
// the camera cut (above), so the part was put somewhere else. Mario Party 2's Honeycomb Havoc walks a player off the
// tree's left edge and back on at its right, every part 1,960 units across, 1.2 of its distance from the eye, and
// most of the camera's parts turn as the players walk, so the camera seemed to turn: where the wrap wasn't taken as
// put back (below), the parts that leapt were drawn partway across the screen, a torso alone for a frame
// (n64hub/mario-party-2-recomp#352). On a play of the minigame (four players, 16:9, 543x300), 7 of its 19
// wraps drew a torso swept across in 15 frames between; after, none, the same 285 far moves all at their new place.
// A swap can also trade two blocks' places as they slide at different speeds, the one's step going on along its way
// as much as across it, so that RT64's rule finds no jump. In each tower's opening pan (four players, 16:9, 640x360,
// 60 Hz), the game put one purple block 204 units up and across onto its partner's place, 3.5 times its step before,
// and its partner 156 units onto its place: the partner leapt, and the block was drawn halfway, over the partner, for
// a frame (n64hub/mario-party-3-recomp#352). So two parts of a camera that traded places leapt, each that moved a
// hundredth of its distance from the eye or more, whether RT64 found a jump or not; this is found as the second is
// drawn, and the first is drawn again. A step onto a new part's place is not a trade (the slot hops at the tower's
// foot are put back), nor is a pan's steady slide. In the 427x240 frames of a 112 s play, the pair was one
// purple patch of 383 pixels in the frame between in all four towers, and two of 201 to 215 each in its neighbours;
// after, two in every frame. The trade was found in that frame alone, once in each tower.
// But a part that moved onto where another still stands took no place: the other drawn in this frame already at its
// place of the frame before, or, not drawn yet, at its place of the frame before that too. Mario Party 3's Thwomp Pull
// lurches its three Thwomps toward the player on each pull, the middle one onto where a part of another model stands
// still, and that Thwomp was put at its new place while the two beside it were drawn halfway, in 12 of 12 pulls
// (n64hub/mario-party-3-recomp#476). Since, all three halfway in each, their tops 151, 147 and 143 rows down a 533x300
// dump in the frame before, the frame between and the game's frame after. A block of Awful Tower swapped or moved onto
// another's place leaves it, or its partner moves too: in 40 s of its build (four computer players, 16:9, 533x300),
// with the check and without it in one build, no frame between was unlike both its neighbours nor had a part off the
// rest, and the parts held were the same places at the same moments.
//
// Where the camera neither turned nor moved, the engine chooses each part's place itself (G_EX_COMPONENT_SKIP or
// INTERPOLATE, its rotation still RT64's, its scale too where it is drawn partway), by RT64's own rule on the part's
// own steps: put at its new place where it moved 5 units or more and, divided by the cosine of its turn from its step
// of the frame before, 10 times as far as that step; drawn partway otherwise. RT64's AUTO divided by the cosine before
// it looked at the 5 units, so a part that eased to a stop and turned back read as a jump however little it moved, and
// a step it never kept (a place interpolated outright, above) read as from rest. Mario Party 3's Frigid Bridges lays
// its bridges as rows of ice blocks, each at its own matrix, and as a player's camera eased along, blocks of a row
// moved a third of a unit back and forth: some were put at their new place and their neighbours drawn partway, and the
// frame between showed a dark hairline across the bridge at the join (n64hub/mario-party-3-recomp#135). On the same
// plan (2340x1234, MSAA 2X, 60 Hz), Mario's quarter at full size over 65 s of play had 35 of 1385 frames between with a
// dark line of 40 pixels or more across the bridge, 7 of them 80 or more; after, 3 of 1539 and none, each a faint edge
// where a block meets the bridge. A minigame's effects (below) keep RT64's AUTO.
// But a part that moved under a hundredth of its distance from the eye didn't jump, whatever its step before: drawn
// partway where it did jump, it is off by half a step that small, a line or two of the console's 240, for one frame
// between, where put at its new place a part that only rattles or sets off holds still for the whole frame. Mario Party
// 2's Bowser Slots shakes its coffins on a still camera, parts 4,500 to 4,900 units from the eye stepping 5 to 10 units
// a frame, back and forth or from rest, a tenth to a fifth of a hundredth of that distance: by RT64's rule each such
// step jumped, and the frames between held them, a still frame amid the motion each time; so too as they set off to be
// shuffled, 30 units from rest. A part the game puts back is put at its new place as before, however little it moved
// (below). On a 231 s play (16:9, dumped at 569x320), 28 frames between were held amid motion, 17 of them over
// Bowser Slots' 11 s, and 138 held a part of the picture, 14 of them there; after, 11 and none there, and 118 and 8.
// Nor did a part that jumped by that rule from a step it took in the frame before, set off from near rest or going on
// at its speed another way, nor one that leapt from there by under a fifth of its distance from the eye onto no other
// part's place, where its camera turned or neither turned nor moved: drawn partway, as a thing set off moves on in the
// frame between, where put at its new place it held still for the whole frame, and the frames before a step tell a
// thing set off from one the game put somewhere else no better than that. Mario Party 2's Bob-omb Barrage has a
// player kick a Bob-omb lying beside them on a still camera: its parts, 850 units from the eye, stepped 1.4 to 7
// units a frame, then 137 to 168 (a sixth to a fifth of that distance), then 158 to 232 turned more than 80 degrees
// from that, then 62, and the first two steps jumped, both frames between holding the Bob-omb where the frame before
// had it. On a play of the minigame (Trinity, 16:9, 640x360), parts that jumped so from under a unit a frame went on
// moving 360 times and stopped 211, the stops players' limbs snapping into a pose. On that plan (1280x720, dumped at
// 640x360), the frame between held the kicked Bob-omb for one present, and 4 frames between held amid motion and 28
// held a part; after, the Bob-omb moved on in every frame, and none and 25 (a splash's last picture, players' parts
// on the ground). A part the game puts somewhere else on a still camera, by under a fifth of its distance and caught
// by no other rule (put back, blinked, traded places), is swept for a frame between; one with no step of the frame
// before, new or come back, is put at its new place as before. Where its camera only moved, a part that leapt is put
// at its new place as before: Awful Tower's blocks stand still in the world as its view scrolls, and a swap leaps
// 0.09 of the distance. On a play of it (16:9, 87 s), no part sprang where its camera stood still, and 16 set off
// there, whole models going on at 37.67 units a frame from rest, 0.03 of their distance, each drawn partway for its
// first step where it held still before; no frame between was unlike both its neighbours.
// But a part that leapt as one with another model's part of its camera, one drawn partway, is drawn partway with it: the
// camera moved them both. How far a part leapt is told against its origin's distance from the eye, and a room's models
// have theirs at the room's middle, wherever what they draw is. Mario Party 3's Data Room sets its camera off from rest
// toward the green computer at 31 units a frame: the computer's panel, 680 units from the eye, set off and was drawn
// partway, and the room and the computer's stem, their origin 224 units from the eye, under it, leapt 0.14 of that and
// were put at their new place, so the stem stood in front of the panel for the frame between. As one is told as for a
// part put back (went_with_part, below). A block of Awful Tower swapped or moved down goes against all that its view
// scrolls, and still leaps: on a play of it (16:9, 21 s of climbing) no part went with another so. In the Data Room all
// 28 parts are drawn partway as the camera sets off, and the stem is in no frame.
// A part whose move since the frame before is that of a part of its model (and copy) drawn before it, where that
// part's matrix of the frame before and its matrix now carry the part's origin to within 5 units of where it is, jumped
// as that part did, so a model that only grew, shrank or turned is put at its new place, or drawn partway, whole.
// Mario Party 3's file select grows a file's chest as it is pointed at and snaps it back to its size as it is picked:
// the lid, hung from its hinge above the body's origin, moved far enough to have jumped and the body didn't, and the
// frame between drew the lid at its new place and the body partway, the sky showing through a gap 3 rows high between
// them at 1440x1080.
// A part put at its new place is put at its new size too: its scale (and skew) taken from the new frame, not RT64's
// AUTO, which interpolates a scale however far the part's place went. Mario Party 2's Tile Driver draws the rope
// between its boards at height 0 and full size, under the raised middle board, while the picture to make is shown,
// then lifts it to 400 at 0.6 of its size, over it, which its camera shows at the same size in the same place; the
// frames between put it at the new height at 0.9, 0.8 and 0.7 of its size, the rope 1.5, 1.33 and 1.17 times as big,
// the divider out past the window's sides for the game's frame (n64hub/mario-party-2-recomp#267). Its turn stays
// RT64's (or its own, above), as a part the game moves fast while it turns reads as a jump too, and turns on evenly.
// But where its camera turned, its turn is the new frame's too: the turn there is the camera's, and drawn partway while
// its place is new, the part swings round its origin, as far as that lies from what it draws. Mario Party 2's
// Skateboard Scamper opens with its camera easing into a turn, and in the frame where that turn passes a quarter of a
// degree, four of its parts drawn first, 6,000 to 18,000 units from the eye, moved 120 to 310 units after steps of 10
// to 41 and were put at their new place (as put back, below), their turn drawn partway: the frame between showed a
// black strip down the left of the picture, 2.4 s into the intro (n64hub/mario-party-2-recomp#171). In 6 plays of the
// intro, 3 drew it; since, none of 18.
//
// A part the game puts back along its way, again and again, is drawn partway from a stand-in. Mario Party 2's Cake
// Factory runs its two conveyor belts as four parts, each stepping about 4 units a frame along its belt and put back 44
// units every 12 frames, a stripe's length, so the stripes seem to run on (later 6 units a frame, put back every 8,
// then every 6 and 5 as the minigame speeds up). RT64 pairs the part with its own place of the frame before, 44 units
// off: put at its new place (it moved 10 times its step), the frame between drew the belt a step on, and the frame
// after held it; interpolated outright (where most of the camera's parts seemed to turn, as they do there frame to
// frame), the frame between swept it 22 units back, halfway. Either way the belt stepped every 12 frames where it ran
// smoothly otherwise (n64hub/mario-party-2-recomp#199). So a part that moved 5 units or more against its step of the
// frame before, and more than twice as far, was put back by its move less that step (48 units there); from the frame
// after that, until 150 frames pass without it put back again, it has a stand-in each frame: its matrix moved on by
// that, loaded under an ID of its own with one vertex, which RT64 makes a transform of, drawing nothing. Where it is
// put back by about as much again (within a quarter) and its stand-in was drawn in the frame before, it is drawn in the
// stand-in's group, interpolated, so the frame between draws it partway from where the stand-in stood, a step behind,
// and its own ID is loaded at its matrix, drawing nothing, so the frame after pairs it as itself. The belts' put-backs
// are 4 to 11 times as far as their step, a ball bouncing back about as far: drawn from a stand-in, the frame between
// would draw it past where it turned. And the frame after a put-back moves against its step too, but a quarter of it or
// less. On the same play of the minigame (16:9, 533x300, 896 game frames of the belts running), 60 and 61 of the frames
// shown swept the upper and the lower belts back, and 7 held the belts alone while the rest of the picture moved;
// after, none, and the belts held only where the whole picture did (the host showing a game frame's second frame as its
// first, 28 times, 67 before).
// And a part is put back only where it stepped on evenly before: its step of the frame before about as long as its step
// before that (within a quarter). Mario Party 2's Bobsled Run bobs a sled's parts as it slides (steps of 4.1, 4.0 and
// 2.6 units, then 11.7 back) and loops a part of the course through steps of 2, 0, 2, 0.6, 0.4, 2, 0 and 2 units, then
// 5 back, each moving back about as far again and again: drawn from a stand-in, the frame between drew them further
// back than they went (the sled about 13 units where it went 11.7), apart from the rest of their model, and the frame
// checker flagged parts off there (n64hub/mario-party-2-recomp#207). The course's own pieces step 21 to 30 units a
// frame, even to within a tenth, and are put back 85 to 103 units every 4 or 5 frames, as the belts are.
// A part put back where all 16 stand-ins are kept takes the one whose part went undrawn longest, where it wasn't drawn
// in the frame before: it is gone. Mario Party 2 puts back parts of the screen before Cake Factory's 33 times in 6
// frames as it ends, and the 16 stand-ins they took were theirs for 150 frames, so the belts, drawn from 2 seconds
// later, ran on without one until 3 seconds after that, 11 put-backs of each part stepping
// (n64hub/mario-party-2-recomp#207). After, each of the belts' 4 parts is drawn from its stand-in 146 times, from its
// first put-back on. A part drawn in the frame before keeps its own: Bobsled Run's course pieces, drawn each frame,
// keep theirs.
// A part put back as another part of its model's copy jumps another way isn't looping: its model swung, the part with
// it. Mario Party 2's Bobsled Run, before the race, swings a part of a character of 16 parts 3.1 units a frame and back
// 10.9 every 12 frames, while the parts beside it swing back the other way, 27.5 and 10.5 units, and the frame between
// drew it from its stand-in 3 times, on past where it turned. Cake Factory swings a part of another back 13.9 units as
// two beside it jump 100 to 135 degrees off it, drawn from its stand-in 3 times, and puts back 6 of a third's 13 parts
// together, 6 to 9 units each but 65 to 77 degrees off one another, drawn 6 times (n64hub/mario-party-2-recomp#207). A
// loop's parts go back alone or along one line: Cake Factory's belts are models of one part each, the screen before a
// minigame scrolls models of 3 and 4 parts, each part put back 8000 units by the same move, and Bobsled Run brings four
// models of 3 parts on toward the eye, one part stepping 16 to 23 units a frame and put back 80 to 115 every 6 or 7
// frames, the other two stepping 5 to 7 and put back 25 to 55 in the same frame, their jumps within 26 degrees of one
// another in all but a few frames, drawn from stand-ins 76 times in one play of the race. So a part put back where
// another part of its copy drawn in the frame jumped off its step (its step less its step of the frame before) by 5
// units or more, more than 60 degrees off this part's jump, is not drawn from its stand-in until 150 frames pass
// without it put back, nor is a part of the copy put back before that part in the frame. On the same plays the two
// swinging parts are refused all 6 of their draws and the four models keep 73 of their 76 at any bound from 37 to 90
// degrees; at 60 the 13-part character keeps 2 of its 6, and the belts keep their 146 each. A model put back whole, its
// parts by one move, is not told from a loop: Bobsled Run's sleds, models of 3 parts standing in the middle of each
// view, are put back 6 to 115 units at a time, all parts by one move. At 30 frames a second they are kept off their
// stand-ins only as no put-back came within a quarter of the one before (27 put-backs of the two found their stand-ins
// kept and drawn the frame before); at 60 they are drawn from them 17 times in a race, in two runs of a few frames
// each. Nor does where a part is put back tell them: a loop's part put back comes back near where its last put-back
// left it only on the screen before a minigame and on the belts; Bobsled Run's four looping models come back 0.9 of
// their back off it (the median), the sleds 0.8 to 1. In the game itself, at 60 frames a second, Cake Factory's
// characters draw nothing from stand-ins (12 draws without the rule, at 30) and its belts 146 each, Bobsled Run's
// swinging part nothing (3 without it), the four looping models 118 and the sleds their 17, the same in two plays.
// A part put back and not drawn from its stand-in (the first time it is put back, or where its stand-in can't be) is
// put at its new place however its camera turned or moved, unless its model's copy swung (above): drawn partway, the
// frame between draws it half its move back, and that move is more than twice its step, where put at its new place it
// holds a step at most. Mario Party 3's Spotlight Swim slides its pool's water, a plane wider than the pool, 4.1 units a
// frame and puts it back 500 units every 126 frames, one length of its texture's tiles. Its camera stands still, but
// most of its parts turn as the swimmers swim, so whether it seemed to turn tipped with the parts tagged after the
// plane, and where it did, the first put-back's frames between drew the water's pattern partway, a jump across the
// whole pool every play or two (n64hub/mario-party-3-recomp#288; every put-back did before the stand-ins). On a play of
// the minigame (1280x720 at 120 Hz), the pool's frames between that put-back were 10.8 to 12.0 off the frame before,
// against 0.3 for the rest of its frames between, and at 3840x2160, 11.6 against 1.2; after, the frames between held at
// the new place (0.0) in two plays, and the put-backs after it were drawn from the stand-in, as before.
// A part that went with another model's part of its camera wasn't put back: the two moved as one, as a camera that
// turns about or pulls back moves everything in its view, and a loop's part is put back alone. So a part is put back
// only where no other model's part, drawn in the frame before too and not put back itself, turned its place of then to
// its place now as it turned itself, to within a hundredth of how far apart they are and a quarter of the part's step.
// Mario Party 1's Bash 'n' Cash orbits its camera round the player in the Bowser suit after a shake, and then pulls
// back: in the orbit's first frame the suit's parts moved 5.5 to 6.1 units, after 0.18 to 0.28 the other way, and in
// the pull-back's, 41 parts of the room and the players moved 26 to 93, after 1.4 to 7.3. Each was taken as put back,
// so the frames between drew it at its new place while what wasn't went partway, and the suit jumped against the room
// (n64hub/mario-party-recomp#380). It is asked both ways, as a part tells of one drawn after it and of one drawn
// before: the room's models are drawn first, with nothing before them to tell, so a part put back is placed as it was
// before that once a later part that wasn't put back turns out to have gone with it. Of the 41, 22 weren't put back as
// they were drawn and 19 were placed again. And within a quarter of its step, as a hundredth of how far apart they are
// tells nothing of a part far off: in the minigame's next scene, pieces that fall 5 units a frame and are put back 10
// to 80, 4,250 units up, each lay within a hundredth of the 4,300 units to a part that stood still, 43 units, so 479
// put-backs of a run were undone where 27 are. On the same plays as above, Mario Party 2's Cake Factory puts its belts'
// parts back 146 or 147 times each and draws each from its stand-in 146 times, as before, and none of Bobsled Run's
// four looping models is taken to have gone with its camera.
// A part that eased to a stop and turned back, then set off past where it turned, is neither put back nor jumped: it
// set off from its easy motion, as a thing let go does. Where a part stepped under 5 units a frame in the frame it
// turned and the frame before (its step against the one before), and on under 5 units a frame since, coming 5 units or
// more back from there, a move of 5 units or more against a step under 5 that lands past where it turned is
// interpolated, however its camera turned or moved, unless it leapt. Mario Party 1's opening bobs its star over the
// green backdrop, 0.08 to 1.61 units a frame, turning at 76.25 high and coming back to 63.09, then sends it up 20 units
// to 83.09, 435 units from the eye: steady, more than twice its step and against it, it was put back, at its new place
// in the frame between, 20.8 pixels of 640 up where the game's own frame had it still. A loop's parts never ease to a
// stop: the belts, the water and the course step on in one direction until put back. And a move along its step is a
// jump as before: on the same play, 451 frames before the star, all 112 parts drawn in one frame move 73 to 88 units
// at once, along their steps of under 5: the 8 of them that had eased and turned would be drawn partway, the rest not.
//
// A model whose texture the game scrolls, moving its vertices' texture coordinates on each frame and not its matrix
// (`mp_model_scrolled`, which a game's hook calls with the model's slot and the texture's width and height in
// texels), has its parts' texture coordinates and vertices interpolated too (gEXMatrixGroup's texcoord and vertex
// components, where every other tag skips them), for the next two frames after a call. The coordinates' component is
// INTERPOLATE and not AUTO, which takes a step only where the part's vertices stand where they stood: Mario Party
// 1's Bombs Away scrolls its sea and moves the sea's vertices in waves on the same frame, so with AUTO the water
// stepped once a game frame while the island and the players on it moved in every one. RT64 wraps the coordinates'
// step at a point (gEXSetTexcoordWrapPoint, written after the part's tag), and the engine sets it to the texture's
// size, so the step where the game wraps the scroll back a whole texture is the scroll's own small one. Mario Party
// 1's opening scrolls its green-screen intro's backdrop, a model filling the screen behind Toad and the star, 4.2
// texels a frame: untagged, every frame between drew the backdrop where the frame before had it, and frame_check
// read the scene as the frame before again, the whole picture, in runs of 20 to 71 frames. On the first map plan
// (1280x720, 60 Hz, 2D backgrounds at 4:3), the picture held amid motion in 139 frames before and 33 after, a part
// held in 175 and 22, a part off the rest in 8 and 3; the backdrop moved 15 pixels a frame (of 640) in each of a
// game frame's two frames, evenly, as the scene ran. A model the game links to a scrolled one (Hu3DModelLink:
// another slot drawing the same data, so the same vertices) takes its scroll too, as its texture moves with it:
// Mario Party 3's Cheep Cheep Chase scrolls one water tile and draws the other three as copies linked to it. Its
// Treadmill Grill scrolls its four belts' 32x64 texture (func_8001E65C_main), and untagged, the belts stepped once a
// game frame while the players and flames on them moved smoothly.
//
// A game gives each frame's display list a size of its own (each scene sets it), and the tags take room in it, four
// commands a part (sixteen more for a stand-in): a part whose tag would leave less than a quarter of the list after it
// is left untagged, for RT64 to pair as before, so the tags never take the room the game draws the rest of its frame
// in.

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>
#include <vector>

#include "display_list.h"
#include "librecomp/helpers.hpp"

namespace {
    constexpr int32_t SLOTS = 128;
    constexpr int32_t CAMERAS = 8;
    // The parts of a model told apart, the copies of a part in one walk, and the queue's places kept.
    constexpr int32_t PARTS = 1 << 12;
    constexpr int32_t COPIES = 1 << 5;
    constexpr int32_t QUEUE = 1024;
    // The IDs' own range, clear of G_EX_ID_IGNORE (0), G_EX_ID_AUTO (all ones) and the engine's other groups: the camera
    // at bit 27, the slot's generation at 24, the slot at 17, the copy at 12 and the part. A slot's generation only has
    // to differ from the frame before's, as an ID is paired with that frame's alone. The bits from MODEL_SHIFT up tell the
    // model apart (its camera, its slot and what the slot held). A course's part has its own range (bits 28 and 29): its
    // camera at 25, its matrix's number at 21, its model's number at 12 and the part.
    constexpr uint32_t ID_BASE = 0x40000000;
    constexpr uint32_t COURSE_ID_BASE = 0x30000000;
    constexpr int COURSE_CAMERA_SHIFT = 25;
    constexpr int COURSE_NUMBER_SHIFT = 21;
    constexpr uint32_t COURSE_MODELS = 1 << 9;
    bool is_course(uint32_t id) {
        return (id >> 28) == (COURSE_ID_BASE >> 28);
    }
    constexpr int CAMERA_SHIFT = 27;
    constexpr int GENERATION_SHIFT = 24;
    constexpr uint32_t GENERATIONS = 1 << 3;
    constexpr int MODEL_SHIFT = 17;
    constexpr int COPY_SHIFT = 12;
    constexpr uint32_t COPY_BITS = (uint32_t)(COPIES - 1) << COPY_SHIFT;
    // A part's draw again (mp_model_again) has its own ID with the top bit set, clear of the IDs below it.
    constexpr uint32_t AGAIN_ID = 0x80000000u;
    // An untagged part's group (the header says why): bit 28, its camera at bit 24 and its model's address (the low 24
    // bits, the same for its whole model), clear of the IDs above, the effects' (0x20000000 up) and a course's.
    constexpr uint32_t UNTAGGED_ID_BASE = 0x10000000;
    constexpr int UNTAGGED_CAMERA_SHIFT = 24;
    constexpr uint32_t UNTAGGED_MODELS = (1u << 24) - 1;
    // A loose part's (queued outside a model's walk, the header says why): bit 27, its camera at bit 24, its model's
    // number (each model numbered as it first comes) at MODEL_SHIFT, the copy at COPY_SHIFT and the part, clear of the
    // ranges above and of G_EX_ID_IGNORE. Its draw again's (AGAIN_ID set) is clear of theirs too.
    constexpr uint32_t LOOSE_ID_BASE = 0x08000000;
    constexpr int LOOSE_CAMERA_SHIFT = 24;
    constexpr uint32_t LOOSE_MODELS = 1 << (LOOSE_CAMERA_SHIFT - MODEL_SHIFT);
    bool is_loose(uint32_t id) {
        return (id >> 27) == (LOOSE_ID_BASE >> 27);
    }
    uint32_t camera_of(uint32_t id) {
        int shift = is_course(id) ? COURSE_CAMERA_SHIFT : (is_loose(id) ? LOOSE_CAMERA_SHIFT : CAMERA_SHIFT);
        return (id >> shift) & (CAMERAS - 1);
    }
    // Commands a tag takes: a gEXEnable, the group (two) and its pop.
    constexpr int32_t TAG_BYTES = 4 * 8;
    // gbi.h's G_MTX_MODELVIEW, for a group of the modelview.
    constexpr uint32_t MODELVIEW = 0;

    // A slot whose texture the game scrolled (mp_model_scrolled): the width and height of the texture, in texels, which
    // the scroll wraps at, and the frame (of mp_model_push's) it last scrolled in. Its parts' groups interpolate their
    // texture coordinates while it scrolls (the header says why).
    struct Scroll {
        int32_t width;
        int32_t height;
        int32_t frame;
    };
    Scroll scrolls[SLOTS];
    // The frame of the last part pushed, which a scroll is kept against.
    int32_t push_frame = 0;
    // How many frames after its last scroll a slot's parts still interpolate their texture coordinates: a frame may come
    // where the slot's walk draws and its scroll is skipped.
    constexpr int32_t SCROLL_FRAMES = 2;
    bool scrolling(const Scroll& scroll) {
        return (scroll.width > 0) && ((uint32_t)(push_frame - scroll.frame) <= (uint32_t)SCROLL_FRAMES);
    }
    // The slots scrolled lately, which a slot drawing the same data looks through.
    int32_t scrolled[SLOTS];
    int32_t scrolled_count = 0;

    // What each slot last held, and how many times it changed, which goes into its parts' IDs.
    gpr slot_data[SLOTS];
    uint32_t slot_generation[SLOTS];

    // The scroll a part's texture coordinates take: its slot's, or that of a slot scrolled lately that holds the same
    // data, a copy the game linked to the scrolled model (its vertices are the same, so the game's scroll moves its
    // texture too: Mario Party 3's Cheep Cheep Chase scrolls one water tile, and its others are linked to it).
    const Scroll* scroll_of(uint32_t id) {
        id &= ~AGAIN_ID;
        if ((id >> 30) != (ID_BASE >> 30)) {
            return nullptr;
        }
        int32_t slot = (int32_t)((id >> MODEL_SHIFT) & (SLOTS - 1));
        if (scrolling(scrolls[slot])) {
            return &scrolls[slot];
        }
        gpr data = slot_data[slot];
        for (int32_t i = 0; i < scrolled_count;) {
            int32_t other = scrolled[i];
            if (!scrolling(scrolls[other])) {
                scrolled[i] = scrolled[--scrolled_count];
                continue;
            }
            if ((data != 0) && (slot_data[other] == data)) {
                return &scrolls[other];
            }
            i++;
        }
        return nullptr;
    }
    // The parts each slot's walk queued (a sum of their numbers mixed, and how many), of the walk going on and of the
    // last one done. And a slot whose data changed, until its first part drawn tells whether it is the same model loaded
    // again (the header says how): the generation it had, and what its last walk with the old data queued.
    uint32_t walk_parts_sum[SLOTS];
    uint32_t walk_parts[SLOTS];
    uint32_t slot_parts_sum[SLOTS];
    uint32_t slot_parts[SLOTS];
    struct Reloaded {
        bool pending;
        uint32_t generation;
        uint32_t parts_sum;
        uint32_t parts;
        uint32_t new_generation;
        int32_t frame;
    };
    Reloaded reloaded[SLOTS];
    // The model being walked (its slot, or -1, its data and the camera).
    int32_t walking = -1;
    gpr walking_data = 0;
    uint32_t walking_camera = 0;
    // How many times each part was queued in the walk so far, kept for the walk it was last counted in.
    uint32_t walk_number = 0;
    uint32_t part_walk[PARTS];
    uint8_t part_copies[PARTS];
    // The camera of the course being drawn, or -1, and each model a course's draw queued, numbered.
    int32_t course_camera = -1;
    std::unordered_map<gpr, uint32_t> course_models;
    // The cells each camera's course draws queued in a frame, each draw's own (the header says why): a cell's model and
    // part, and where its sort's matrix lies from the draw's stack. A camera's draws are told apart by their order in
    // the frame. And the draw going on: its cells, its matrix and its cells left out, to be queued again.
    struct CourseCell {
        gpr model;
        int32_t part;
        int32_t sort;
    };
    constexpr int32_t COURSE_CELLS = 512;
    constexpr int32_t COURSE_DRAWS = 8;
    struct CourseDraw {
        int32_t frame;
        int32_t count;
        CourseCell cells[COURSE_CELLS];
    };
    CourseDraw course_draws[CAMERAS][COURSE_DRAWS];
    int32_t course_draw_frame[CAMERAS];
    int32_t course_draw_index[CAMERAS];
    CourseDraw course_now;
    gpr course_mtx = 0;
    CourseCell course_left[COURSE_CELLS];
    int32_t course_left_count = 0;
    bool course_queuing_left = false;
    bool course_full = false;
    // Each model a loose part was queued of, numbered.
    std::unordered_map<gpr, uint32_t> loose_models;
    // The matrices each camera drew a course's parts through in the frame and in the frame before (their sixteen words
    // and elements) and each one's number in its parts' IDs, below 15 (two frames' matrices); 15 is a part's past them.
    constexpr int32_t COURSE_MATRICES = 7;
    constexpr uint32_t COURSE_PAST = 15;
    struct CourseMatrix {
        uint32_t words[16];
        float elements[16];
        uint32_t number;
    };
    CourseMatrix course_matrices[CAMERAS][COURSE_MATRICES];
    int32_t course_matrix_count[CAMERAS];
    CourseMatrix course_before[CAMERAS][COURSE_MATRICES];
    int32_t course_before_count[CAMERAS];
    int32_t course_frame = 0;
    // The last course part's matrix load (the frame, its camera and the matrix's words) and where the list went on
    // after its draw, for a part drawn through it (the header says why).
    struct CourseLoad {
        bool valid;
        int32_t frame;
        uint32_t camera;
        uint32_t words[16];
        gpr end;
    };
    CourseLoad course_load{};
    // The part being drawn through that load: its gSPMatrix's place in the list (0 for none), and its ID (0 for a part
    // whose ID was already drawn in the frame), whether it is interpolated and its camera, for its ID's load after it.
    gpr through_matrix = 0;
    uint32_t through_id = 0;
    bool through_keep = false;
    uint8_t through_jumped = 0;
    uint32_t through_camera = 0;
    // The IDs of the parts drawn through another's load in the frame, each loaded at the next part's push: its ID,
    // whether it is interpolated and whether it jumped, its camera and its gSPMatrix's two words.
    struct Unloaded {
        uint32_t id;
        bool keep;
        uint8_t jumped;
        uint32_t camera;
        uint32_t word0;
        uint32_t word1;
    };
    constexpr int32_t UNLOADED = 32;
    Unloaded unloaded[UNLOADED];
    int32_t unloaded_count = 0;
    int32_t unloaded_frame = 0;
    // F3DEX2's gSPMatrix: its command, and a load of the modelview with no push (the bits of its parameters).
    constexpr uint32_t G_MTX_COMMAND = 0xDA;
    constexpr uint32_t MTX_MODELVIEW_LOAD = 0x03;
    // A load of one vertex into the first (gSPVertex, F3DEX2), and gDPNoOp.
    constexpr uint32_t ONE_VERTEX = 0x01001002;
    constexpr uint32_t NOOP = 0x00000000;
    // gSPDisplayList and gSPBranchList (F3DEX2).
    constexpr uint32_t G_DL = 0xDE000000;
    constexpr uint32_t G_DL_BRANCH = 0xDE010000;
    // Commands a part's ID's load takes: its group (two), the matrix, the vertex and the pop; and a gEXEnable first.
    constexpr int32_t LOAD_BYTES = 5 * 8;
    // Each place in the queue's ID, 0 for an untagged part.
    uint32_t queued[QUEUE];
    // Each place's model, as mp_model_queued gives it, which an untagged part's group is told by.
    gpr queued_model[QUEUE];
    // Each place's how-manyth copy of its part its model's walk queued it as (mp_model_queued), from 0; NO_RANK where
    // it wasn't walked.
    constexpr uint8_t NO_RANK = 0xFF;
    uint8_t queued_rank[QUEUE];
    // Its matrix, where its game says it (mp_model_queued_at, or mp_model_queued_matrix), and the queueing it came in: a
    // camera's queue is filled before the first of it is drawn, so each queueing after a part drawn is another, and the
    // places of one before it hold what that one left there. witness says whether its game's slots may be told by it
    // (went_with_queue): as mp_model_queued_at says it, not mp_model_queued_matrix.
    struct QueuedAt {
        gpr mtx;
        uint32_t queueing;
        bool witness;
    };
    QueuedAt queued_at[QUEUE];
    uint32_t queueing = 1;
    bool queueing_drawn = false;
    // The places the queueing going on filled, up to the last one's.
    int32_t queued_end = 0;
    // The queueing each slot's walk last queued a part in, a camera each.
    uint32_t slot_queued[CAMERAS][SLOTS];
    // A part goes into a queue: the first since a part was drawn starts the next queueing.
    void queueing_on() {
        if (queueing_drawn) {
            queueing_drawn = false;
            queueing++;
            queued_end = 0;
        }
    }
    bool pushed = false;
    bool again_pushed = false;
    // Where the part being drawn starts in the list (mp_model_push's `at`), for boo_writes_depth.
    gpr part_start = 0;
    // The frame's display list and its length in bytes, as mp_model_push was given them, for banner_nearer.
    gpr part_list = 0;
    int32_t part_list_bytes = 0;

    // A part's matrix's axes (its first three rows, each made 1 long, or 0) and its determinant's sign (0 where it
    // collapses what it draws). And whether it collapses only one way, onto a plane, so that it still draws something
    // flat (the header says why that is told apart).
    struct Pose {
        float axes[3][3];
        int8_t sign;
        bool flat;
    };
    // An ID's pose in the frame it was last drawn, and the axis it turned about since the frame before that (1 long), where
    // that turn was 10 degrees or more and interpolated, or 0. Its origin in that frame, and in the frame it was drawn
    // in before that. And its matrix's first three rows in that frame, as they are. And its step into that frame before
    // (its origin there less its origin in the frame before that), where it was drawn in both, or 0.
    struct Seen {
        int32_t frame;
        Pose pose;
        float spin[3];
        float origin[3];
        int32_t before_frame;
        float before[3];
        float rows[9];
        bool before_stepped;
        float before_step[3];
        // Its pose in the frame it was drawn in before that, where it was drawn in one.
        Pose before_pose;
        // Whether it eased to a stop and turned back (both steps under 5 units) and stepped under 5 units a frame since,
        // and its origin where it turned. And whether it set off into that frame from there (the header says how).
        bool eased;
        float eased_at[3];
        bool set_off;
        // Whether it jumped by RT64's rule but moved under a hundredth of its distance from the eye, so that it didn't,
        // unless it was put back (the header says how).
        bool hopped;
        // The axis it turned about against its body (body_of) since the frame before, as spin, or 0.
        float limb_spin[3];
        // Whether it turned too far since the frame before to be interpolated.
        bool turned_over;
        // The way to it from its body's origin as the body sees it, a unit long, where it was first drawn with its body
        // in two frames in a row, or 0.
        float stood[3];
    };
    // 1 + 2 cos(75 degrees): the trace of a turn of 75 degrees.
    constexpr float TURN_TRACE = 1.5176f;
    // 1 + 2 cos(135 degrees): the trace of a turn of 135 degrees.
    constexpr float FLIP_TRACE = -0.4142f;
    // 2 sin(10 degrees): how long a turn's axis (below) is at 10 degrees.
    constexpr float SPIN_AXIS = 0.3473f;
    // 1 + 2 cos(10 degrees): the trace of a turn of 10 degrees.
    constexpr float SPIN_TRACE = 2.9696f;
    // cos(30 degrees): how near a turn's axis is to the one before, at least, to go on with it.
    constexpr float SPIN_SAME = 0.8660f;
    // How far a part moved in a frame, at least, for its move back to about where it was the frame before to be a blink: a
    // tenth of its distance from the eye.
    constexpr float BLINK = 0.1f;
    // How far from its place of the frame before that such a move may bring it, at most, to be a blink back (the header
    // says why): a quarter of the move.
    constexpr float BLINK_BACK = 0.25f;
    // How far a part that turned far may lie from where its step of the frame before goes on to, at most, to have only
    // turned on its way (the header says how): a quarter of its step.
    constexpr float ALONG = 0.25f;
    // 4 (1 - cos(0.25 degrees)): the sum of a pose's axes' squared differences from one turned a quarter of a degree
    // from it.
    constexpr float TURNING = 3.81e-5f;
    // The least squared sine of the angle between two of a matrix's rows for them to span a plane: about 0.06 degrees.
    constexpr float FLAT_SPAN = 1e-6f;
    std::unordered_map<uint32_t, Seen> seen;
    int32_t seen_frame = 0;
    // How far a part's direction from its body's origin comes to be from where it first stood, as the body sees it, at
    // least, for its model to be a figure (the header says why): about 3 degrees.
    constexpr float JOINTED = 0.05f;
    // Each model's last frame drawn in (its ID's bits from MODEL_SHIFT up), whether it was drawn in the frame before
    // that one, and whether it is a figure: a part of it moved against its body since it came.
    struct ModelSeen {
        int32_t frame;
        bool before;
        bool figure;
    };
    std::unordered_map<uint32_t, ModelSeen> models_seen;

    // Whether the part's model was drawn in the frame before, its frame now noted.
    bool model_drawn_before(uint32_t id, int32_t frame) {
        if (models_seen.size() > SLOTS * 64) {
            for (auto it = models_seen.begin(); it != models_seen.end();) {
                it = ((frame - it->second.frame) > 60) ? models_seen.erase(it) : std::next(it);
            }
        }
        auto [it, added] = models_seen.try_emplace(id >> MODEL_SHIFT, ModelSeen{ frame, false, false });
        if (!added && (it->second.frame != frame)) {
            it->second.before = (it->second.frame == frame - 1);
            it->second.figure = it->second.figure && it->second.before;
            it->second.frame = frame;
        }
        return it->second.before;
    }

    // Whether the part's model is a figure.
    bool is_figure(uint32_t id) {
        auto it = models_seen.find(id >> MODEL_SHIFT);
        return (it != models_seen.end()) && it->second.figure;
    }

    // A part's copies (its ID less the copy): how many its model's last walk queued, and those drawn in a frame, each
    // number's origin and its step from the frame before (where its number was drawn then), and those of the frame
    // before.
    // A copy's place and step in the world too, where its camera's view was known (world_place).
    struct Copy {
        float origin[3];
        float step[3];
        bool world;
        float place[3];
        float place_step[3];
        uint8_t rank;
    };
    struct Copies {
        uint32_t walk;
        int32_t walked;
        int32_t frame;
        uint32_t taken;
        uint32_t stepped;
        Copy now[COPIES];
        uint32_t had;
        uint32_t had_stepped;
        Copy before[COPIES];
    };
    std::unordered_map<uint32_t, Copies> copies;
    // Whether the last copy numbered was a part drawn once that seemed to blink (copy_number), its number kept.
    bool copy_blinked = false;
    // How far a copy may lie from where its step of the frame before puts it, to take that copy's number: a fiftieth of
    // its distance from the eye, and a quarter of it from where a copy first drawn in the frame before was.
    constexpr float COPY_NEAR = 0.02f;
    constexpr float COPY_NEW = 0.25f;
    // How much nearer to a model's way another slot's part must lie to have the model of the two: a quarter as far off it.
    constexpr float CLAIMING = 0.25f;
    // How much a part drawn once may change its distance from the eye, at most, as a camera turns about its eye: a
    // hundredth.
    constexpr float SAME_DISTANCE = 0.01f;

    // The frame's tags so far: where each part's origin is in its camera's view, where its group command is in the
    // list, whether it is drawn at its own matrix, whether it turned more than 75 degrees, going on with its turn, and
    // whether it jumped. And where the group commands of the part's draws again (mp_model_again) are, which follow its
    // own.
    constexpr int32_t AGAINS = 4;
    struct Placed {
        uint32_t id;
        float origin[3];
        gpr group;
        bool own;
        bool keep;
        bool went_on;
        // Whether it turned far on its way: its place interpolated, its turn at its own (the header says why).
        bool spun;
        // Whether it turned 10 degrees or more, or turned far on its way.
        bool turns;
        uint8_t jumped;
        // How far it jumped before it was found put back (wrap_tag), for where its model's copy turns out to have swung.
        uint8_t jumped_before;
        // Whether it jumped by RT64's rule but moved too little to have jumped (Seen), so that it is put at its new
        // place only where it was put back (wrap_tag).
        bool hopped;
        bool course;
        // Whether its being drawn at its own matrix draws the parts at its place at theirs too (the header says why).
        bool spreads;
        // Whether it does so to every part of its model's copy, a figure's.
        bool whole;
        // Whether it is a part of a model not drawn in the frame before, whose place is a nearer one (the header says
        // why).
        bool fresh;
        // Whether it seemed to blink (copy_number): drawn at its own matrix unless its camera flew.
        bool doubt;
        // Whether it seemed to blink back (interpolated): drawn at its own matrix unless its camera flew and carried it,
        // which a part that didn't blink tells (carried_back; the header says why). And whether one did.
        bool back;
        bool carried;
        // Whether it was drawn in the frame before, its origin then, and its matrix's first three rows then and now,
        // for the parts of its model drawn after it (the header says why).
        bool stepped;
        float was[3];
        float was_rows[9];
        float rows[9];
        uint8_t agains;
        gpr again[AGAINS];
        // The stand-in's ID it is drawn in (put back, the header says how), or 0.
        uint32_t wrap_id;
        // Whether it was drawn in the two frames before, and then its jump off its step: its step into this frame less
        // its step into the frame before. And the stand-in it was put back under in this frame, or -1 (wrap_tag; the
        // header says why).
        bool jumps;
        float jump[3];
        int32_t wrapped;
        // Its sparkles' groups (split_sparkles): the first's place in sparkle_groups, and how many.
        uint16_t sparkle_first;
        uint16_t sparkles;
    };
    constexpr size_t PLACED = 512;
    Placed placed[PLACED];
    size_t placed_count = 0;
    int32_t placed_frame = 0;
    // The part being drawn's place in `placed`, or -1, for split_sparkles.
    int32_t part_placed = -1;
    // A sparkle's group in the frame's display list (split_sparkles): where it is, its ID and whether the sparkle jumped,
    // written again with its part's group (regroup).
    struct SparkleGroup {
        gpr at;
        uint32_t id;
        bool jumped;
    };
    constexpr size_t SPARKLE_GROUPS = 2048;
    SparkleGroup sparkle_groups[SPARKLE_GROUPS];
    size_t sparkle_group_count = 0;
    // Each camera's parts interpolated and paired in the frame so far, how many of them turned, how many moved 5
    // units or more since the frame before and how many flew, and whether either of the first two is most of them,
    // which their groups say.
    int32_t paired_parts[CAMERAS];
    int32_t turned_parts[CAMERAS];
    int32_t moved_parts[CAMERAS];
    int32_t flown_parts[CAMERAS];
    uint8_t turning_camera[CAMERAS];
    // How far a part moved in a frame, at least, for RT64 to put it at its new place where it had no step before, and
    // to have jumped (the header says how), and how many times its step of the frame before, along its way, at least.
    constexpr float MOVING = 5.0f;
    constexpr float JUMPING = 10.0f;
    // How far a part moved in a frame, at least, to have leapt (the header says how): a twentieth of its distance from
    // the eye.
    constexpr float LEAPING = 0.05f;
    // How far a part that leapt moved in a frame, at least, to be put at its new place however its camera turned (the
    // header says how): 0.8 of its distance from the eye, past what a turn of 45 degrees moves it.
    constexpr float FLINGING = 0.8f;
    // How far a part moved in a frame, at least, to have leapt onto another's place (the header says how): a
    // hundredth of its distance from the eye.
    constexpr float TAKING = 0.01f;
    // How far a part moved in a frame, at least, to have jumped at all (the header says how): a hundredth of its
    // distance from the eye.
    constexpr float HOPPING = 0.01f;
    // How far a part that leapt moved in a frame, at most, to have sprung off (the header says how): a fifth of its
    // distance from the eye.
    constexpr float SPRINGING = 0.2f;
    // How far a part moved in a frame, at least, to have flown with its camera (the header says how): a fortieth of
    // its distance from the eye.
    constexpr float FLYING = 0.025f;
    // How near the eye a part's way passes, at most, for it to have passed the eye (the header says how): two and a
    // half times how far it came along the line of sight in its step.
    constexpr float PASSING = 2.5f;
    // How far a part that passed the eye may stand off where another model's part would carry it, at most, to have
    // gone with it (the header says how): a hundredth of how far apart they are.
    constexpr float WENT_WITH = 0.01f;
    // And how far off there of its own step, at most, for that to tell of its step at all where the two are far apart
    // (the header says why): a quarter.
    constexpr float WENT_STEP = 0.25f;
    // How far a part's camera's eye may have moved, at most, for the part to have come past it of its own (the header
    // says how): half as far as the part's step.
    constexpr float EYE_SHARE = 0.5f;
    // A part the game puts back along its way again and again by about the same move (the header says how): its ID, that
    // move less its step of the frame before, the frame it was last put back in, the last frame its stand-in was drawn
    // in and the last frame the part was. And whether it was put back as another part of its model's copy jumped
    // another way, since it was first: never drawn from its stand-in. The stand-in's ID is its place here, in a range
    // clear of the engine's other groups and the HUD's.
    struct Wrap {
        uint32_t id;
        float back[3];
        int32_t wrapped;
        int32_t stood;
        int32_t seen;
        bool with_model;
    };
    constexpr int32_t WRAPS = 16;
    Wrap wraps[WRAPS];
    constexpr uint32_t WRAP_ID_BASE = 0x01000000;
    // How long a part is kept as put back, not put back again: 5 seconds of the game's 30 frames.
    constexpr int32_t WRAP_KEPT = 150;
    // How far a move back may lie from the one before, at most, to be the same: a quarter of that one.
    constexpr float WRAP_SAME = 0.25f;
    // How near a jump of another part of a put-back part's model's copy lies to the part's own, at most, to be along
    // it, its put-back (the header says how): the cosine of 60 degrees.
    constexpr float WRAP_ALONG = 0.5f;
    // A stand-in's commands: its gEXEnable and group (three), a branch past its matrix (eight commands of floats), the
    // matrix's load (two), one vertex and the pop; more than the part's own ID's load (wrap_tag) takes.
    constexpr int32_t STAND_IN_BYTES = 16 * 8;

    // Whether a part is drawn interpolated: kept, and where it seemed to blink, its camera flew (most of its parts
    // flew), and where it seemed to blink back, that camera carried it.
    bool drawn_kept(const Placed& p, uint32_t camera) {
        return p.keep && (!p.back || p.carried) &&
               (!(p.doubt || p.back) || ((flown_parts[camera] * 2) > paired_parts[camera]));
    }
    // How far a part jumped, and how far its camera turned or moved (the header says how), each the same three steps:
    // a part is put at its new place where it jumped further than its camera turned or moved.
    constexpr uint8_t STILL = 0;
    constexpr uint8_t JUMPED = 1;
    constexpr uint8_t LEAPT = 2;
    // Put back with no stand-in to be drawn from: put at its new place however its camera turned (the header says why).
    constexpr uint8_t PUT_BACK = 3;
    // Leapt further than any turn of its camera moves it: put at its new place however its camera turned (the header
    // says why).
    constexpr uint8_t FLUNG = 4;
    // Jumped from a known step, near rest or going on: drawn partway however its camera turned or moved, and taken as
    // having jumped for all else (the header says why).
    constexpr uint8_t STARTED = 5;
    // Leapt from a known step, near rest, by under a fifth of its distance from the eye and onto no other part's place:
    // put at its new place where its camera only moved, drawn partway otherwise (the header says why).
    constexpr uint8_t SPRANG = 6;
    constexpr uint8_t CAMERA_MOVED = 1;
    constexpr uint8_t CAMERA_TURNED = 2;

    // How far a part's origin is, squared, from where another part by's matrix now puts it, its place off by that of the
    // frame before, by's matrix of then and its origin of then; not finite where by's matrix of then collapsed.
    float carried_off(const Placed& by, const Placed& part) {
        const float* a = by.was_rows;
        float inv[9] = {
            a[4] * a[8] - a[5] * a[7], a[2] * a[7] - a[1] * a[8], a[1] * a[5] - a[2] * a[4],
            a[5] * a[6] - a[3] * a[8], a[0] * a[8] - a[2] * a[6], a[2] * a[3] - a[0] * a[5],
            a[3] * a[7] - a[4] * a[6], a[1] * a[6] - a[0] * a[7], a[0] * a[4] - a[1] * a[3],
        };
        float det = a[0] * inv[0] + a[1] * inv[3] + a[2] * inv[6];
        if (!std::isfinite(det) || (det == 0.0f)) {
            return INFINITY;
        }
        float local[3];
        for (int c = 0; c < 3; c++) {
            local[c] = 0.0f;
            for (int r = 0; r < 3; r++) {
                local[c] += (part.was[r] - by.was[r]) * inv[r * 3 + c] / det;
            }
        }
        float d = 0.0f;
        for (int c = 0; c < 3; c++) {
            float to = by.origin[c];
            for (int r = 0; r < 3; r++) {
                to += local[r] * by.rows[r * 3 + c];
            }
            d += (part.origin[c] - to) * (part.origin[c] - to);
        }
        return d;
    }

    // Whether a part's move since the frame before is its model's part by's: where by's matrix of the frame before put
    // the part's origin of then, by's matrix now puts it within 5 units of its origin now.
    bool carried(const Placed& by, const Placed& part) {
        const float d = carried_off(by, part);
        return std::isfinite(d) && (d < (MOVING * MOVING));
    }

    // Whether a part went with another model's part by of its camera, that part drawn in the frame before too and not
    // put back itself (the header says why): to within a hundredth of how far apart they are, as went_with's, and a
    // quarter of the part's step.
    bool went_with_part(const Placed& by, const Placed& part) {
        if (by.course || !by.stepped || (by.wrapped >= 0) || (by.jumped == PUT_BACK) ||
            (camera_of(by.id) != camera_of(part.id)) || ((by.id >> MODEL_SHIFT) == (part.id >> MODEL_SHIFT))) {
            return false;
        }
        float apart = 0.0f;
        float step = 0.0f;
        for (int c = 0; c < 3; c++) {
            apart += (part.origin[c] - by.origin[c]) * (part.origin[c] - by.origin[c]);
            step += (part.origin[c] - part.was[c]) * (part.origin[c] - part.was[c]);
        }
        const float off = carried_off(by, part);
        return std::isfinite(off) && (off <= ((WENT_WITH * WENT_WITH * apart) + 1.0f)) &&
               (off <= (WENT_STEP * WENT_STEP * step));
    }

    // Whether a part went with one of the parts drawn before it in this frame.
    bool went_with_drawn(const Placed& part) {
        for (size_t i = 0; i < placed_count; i++) {
            if (went_with_part(placed[i], part)) {
                return true;
            }
        }
        return false;
    }

    // Whether a part leapt (or was flung, or sprang), told against its distance from the eye alone.
    bool leapt_off(const Placed& p) {
        return (p.jumped == LEAPT) || (p.jumped == FLUNG) || (p.jumped == SPRANG);
    }
    // Whether a part that leapt was moved by its camera, as another model's part by, which is drawn partway (the header
    // says why).
    bool leapt_with(const Placed& by, const Placed& part) {
        return leapt_off(part) && part.stepped && !by.own && ((by.jumped == STILL) || (by.jumped == STARTED)) &&
               went_with_part(by, part);
    }

    // Whether a part that seemed to blink back was moved by its camera, as another part by of it, which didn't seem to
    // blink: where by's matrix carries it is within a quarter of its step of where it is (the header says why).
    bool carried_back(const Placed& by, const Placed& part) {
        if (!part.back || by.back || by.doubt || by.own || by.course || !by.stepped ||
            (camera_of(by.id) != camera_of(part.id))) {
            return false;
        }
        float step = 0.0f;
        for (int c = 0; c < 3; c++) {
            step += (part.origin[c] - part.was[c]) * (part.origin[c] - part.was[c]);
        }
        const float off = carried_off(by, part);
        return std::isfinite(off) && (off <= (WENT_STEP * WENT_STEP * step));
    }

    // Whether two origins are one place: within a hundredth of their distance from the eye (or share of it).
    bool same_place(const float a[3], const float b[3], float share = 0.01f) {
        float d = 0.0f;
        float r = 0.0f;
        for (int c = 0; c < 3; c++) {
            d += (a[c] - b[c]) * (a[c] - b[c]);
            r = std::fmax(r, std::fmax(std::fabs(a[c]), std::fabs(b[c])));
        }
        return std::sqrt(d) <= (r * share + 0.01f);
    }
    // The place of a model new in a frame, for the parts it draws at their own matrix with it: a thousandth of their
    // distance from the eye (the header says why).
    constexpr float NEW_PLACE = 0.001f;

    // The half height of what each camera sees at a distance of 1 (the tangent of half its field of view's height), 0
    // where the game hasn't told it (mp_model_lens, mp_model_camera).
    float lens[CAMERAS];
    // The most of what a camera sees, of its height, that is one place for the parts held together (the header says why).
    constexpr float PLACE_OF_VIEW = 0.02f;

    // The share of the distance from the eye that is one place for the parts a camera draws at their own matrix together.
    float held_share(uint32_t camera) {
        const float seen_height = (camera < (uint32_t)CAMERAS) ? 2.0f * lens[camera] : 0.0f;
        return (seen_height > 0.0f) ? std::fmin(0.01f, seen_height * PLACE_OF_VIEW) : 0.01f;
    }

    // Each camera's view when it was last set up (its eye in the world, the way it faces and how far the eye moved, in
    // its near plane's distances, and how far it moved in the world since the setup before, infinitely far where that
    // isn't known or it jumped), and whether it cut to another shot there. And what takes a point of its view back
    // into the world (where its view can be inverted), and how many times it was set up since the frame's first part.
    struct View {
        bool known;
        float eye[3];
        float forward[3];
        float step;
        float moved;
        bool world;
        float t[3];
        float to_world[3][3];
        int32_t setups;
    };
    View views[CAMERAS];
    bool cut[CAMERAS];
    // Whether each camera was set up once for the frame, so its view is the one its parts were drawn with, and the frame
    // that was told for.
    bool single_view[CAMERAS];
    int32_t single_view_frame = -1;
    // The camera last set up, whose queue is drawn next.
    int32_t drawing_camera = -1;

    // An element of a Mtx (the N64's fixed point, the integer halves of all sixteen first and then their fractions), its
    // sign kept: put together as a signed whole, as an unsigned fraction made a negative one read near 65536.
    float element(uint8_t* rdram, gpr mtx, int i) {
        int32_t whole = (int16_t)MEM_H(i * 2, mtx);
        uint32_t fraction = (uint16_t)MEM_HU(32 + i * 2, mtx);
        return (float)(int32_t)(((uint32_t)whole << 16) | fraction) / 65536.0f;
    }

    Pose pose(uint8_t* rdram, gpr mtx) {
        float m[3][3];
        for (int r = 0; r < 3; r++) {
            for (int c = 0; c < 3; c++) {
                m[r][c] = element(rdram, mtx, r * 4 + c);
            }
        }
        float det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                    m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
        Pose result;
        result.sign = (det > 0.0f) ? 1 : ((det < 0.0f) ? -1 : 0);
        // Flat: two of its rows still span a plane (their cross product isn't 0, against their lengths).
        result.flat = false;
        for (int a = 0; (result.sign == 0) && !result.flat && (a < 3); a++) {
            const float* u = m[a];
            const float* v = m[(a + 1) % 3];
            float cross[3] = { u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0] };
            float spanned = cross[0] * cross[0] + cross[1] * cross[1] + cross[2] * cross[2];
            float lengths = (u[0] * u[0] + u[1] * u[1] + u[2] * u[2]) * (v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
            result.flat = spanned > (FLAT_SPAN * lengths);
        }
        for (int r = 0; r < 3; r++) {
            float length = std::sqrt(m[r][0] * m[r][0] + m[r][1] * m[r][1] + m[r][2] * m[r][2]);
            for (int c = 0; c < 3; c++) {
                result.axes[r][c] = (length > 0.0f) ? (m[r][c] / length) : 0.0f;
            }
        }
        return result;
    }

    // The turn from one pose to the other (before's axes inverted, which is their transpose, times now's): its trace,
    // 1 + 2 cos(angle), the sum of their axes' products, and its axis, from its antisymmetric part, 2 sin(angle) long.
    float turn_between(const Pose& before, const Pose& now, float axis[3]) {
        float t[3][3];
        for (int r = 0; r < 3; r++) {
            for (int c = 0; c < 3; c++) {
                t[r][c] = before.axes[0][r] * now.axes[0][c] + before.axes[1][r] * now.axes[1][c] +
                          before.axes[2][r] * now.axes[2][c];
            }
        }
        axis[0] = t[1][2] - t[2][1];
        axis[1] = t[2][0] - t[0][2];
        axis[2] = t[0][1] - t[1][0];
        return t[0][0] + t[1][1] + t[2][2];
    }

    // A pose as a body's axes see it: the same however the body turned, and the camera.
    Pose against(const Pose& part, const Pose& body) {
        Pose result = part;
        for (int r = 0; r < 3; r++) {
            for (int c = 0; c < 3; c++) {
                result.axes[r][c] = part.axes[r][0] * body.axes[c][0] + part.axes[r][1] * body.axes[c][1] +
                                    part.axes[r][2] * body.axes[c][2];
            }
        }
        return result;
    }

    // Whether a part turned at all from one pose to the other (a quarter of a degree or more), told by its axes'
    // differences, which a turn that small leaves clearer than the trace.
    bool turning(const Pose& before, const Pose& now) {
        float sum = 0.0f;
        for (int r = 0; r < 3; r++) {
            for (int c = 0; c < 3; c++) {
                float d = now.axes[r][c] - before.axes[r][c];
                sum += d * d;
            }
        }
        return sum >= TURNING;
    }

    // Whether the camera cut to another shot since its view before (the header says how it is told). A view that can't
    // be read so (no perspective, a matrix that can't be inverted) is never a cut, and is forgotten.
    bool camera_cut(uint8_t* rdram, gpr view, gpr projection, View& last) {
        bool known = last.known;
        last.known = false;
        last.moved = INFINITY;

        // The near plane's distance, from a perspective that sets w from z (w = z * m23): m32 / (m22 + m23).
        float m22 = element(rdram, projection, 10);
        float m23 = element(rdram, projection, 11);
        float m32 = element(rdram, projection, 14);
        float near_distance = ((m22 + m23) != 0.0f) ? std::fabs(m32 / (m22 + m23)) : 0.0f;
        if ((m23 == 0.0f) || !std::isfinite(near_distance) || (near_distance <= 0.0f)) {
            return false;
        }

        // The view takes a point of the world v to v R + t (a row vector): the eye is -t R^-1, and the way it faces is
        // the camera's z axis in the world, R^-1's last row.
        float m[3][3];
        float t[3];
        for (int r = 0; r < 3; r++) {
            for (int c = 0; c < 3; c++) {
                m[r][c] = element(rdram, view, r * 4 + c);
            }
            t[r] = element(rdram, view, 12 + r);
        }
        float det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                    m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
        if (!std::isfinite(det) || (det == 0.0f)) {
            return false;
        }
        float inv[3][3] = {
            { m[1][1] * m[2][2] - m[1][2] * m[2][1], m[0][2] * m[2][1] - m[0][1] * m[2][2], m[0][1] * m[1][2] - m[0][2] * m[1][1] },
            { m[1][2] * m[2][0] - m[1][0] * m[2][2], m[0][0] * m[2][2] - m[0][2] * m[2][0], m[0][2] * m[1][0] - m[0][0] * m[1][2] },
            { m[1][0] * m[2][1] - m[1][1] * m[2][0], m[0][1] * m[2][0] - m[0][0] * m[2][1], m[0][0] * m[1][1] - m[0][1] * m[1][0] },
        };
        float eye[3];
        float forward[3];
        float length = 0.0f;
        for (int c = 0; c < 3; c++) {
            eye[c] = -(t[0] * inv[0][c] + t[1] * inv[1][c] + t[2] * inv[2][c]) / det;
            forward[c] = inv[2][c];
            length += forward[c] * forward[c];
        }
        length = std::sqrt(length);
        if (!std::isfinite(length) || (length == 0.0f)) {
            return false;
        }
        for (int c = 0; c < 3; c++) {
            forward[c] /= length;
        }

        float step = 0.0f;
        float turn = 1.0f;
        if (known) {
            float d[3] = { eye[0] - last.eye[0], eye[1] - last.eye[1], eye[2] - last.eye[2] };
            step = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) / near_distance;
            turn = forward[0] * last.forward[0] + forward[1] * last.forward[1] + forward[2] * last.forward[2];
        }
        constexpr float MAX_TURN_COSINE = 0.7071f;
        constexpr float MIN_JUMP = 8.0f;
        constexpr float MIN_JUMP_RATIO = 4.0f;
        bool jumped = known && std::isfinite(step) && std::isfinite(turn) &&
                      ((turn < MAX_TURN_COSINE) || ((step > MIN_JUMP) && (step > last.step * MIN_JUMP_RATIO)));
        last.known = true;
        for (int c = 0; c < 3; c++) {
            last.eye[c] = eye[c];
            last.forward[c] = forward[c];
        }
        last.step = jumped ? 0.0f : step;
        last.moved = (known && !jumped && std::isfinite(step)) ? (step * near_distance) : INFINITY;
        return jumped;
    }

    // What takes a point of the camera's view back into the world: the view takes a point of the world v to v R + t (a
    // row vector), so the point p of the view was (p - t) R^-1. None where R can't be inverted.
    void read_world(uint8_t* rdram, gpr view, View& v) {
        float m[3][3];
        for (int r = 0; r < 3; r++) {
            for (int c = 0; c < 3; c++) {
                m[r][c] = element(rdram, view, r * 4 + c);
            }
            v.t[r] = element(rdram, view, 12 + r);
        }
        float det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                    m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
        v.world = std::isfinite(det) && (det != 0.0f);
        if (!v.world) {
            return;
        }
        float inv[3][3] = {
            { m[1][1] * m[2][2] - m[1][2] * m[2][1], m[0][2] * m[2][1] - m[0][1] * m[2][2], m[0][1] * m[1][2] - m[0][2] * m[1][1] },
            { m[1][2] * m[2][0] - m[1][0] * m[2][2], m[0][0] * m[2][2] - m[0][2] * m[2][0], m[0][2] * m[1][0] - m[0][0] * m[1][2] },
            { m[1][0] * m[2][1] - m[1][1] * m[2][0], m[0][1] * m[2][0] - m[0][0] * m[2][1], m[0][0] * m[1][1] - m[0][1] * m[1][0] },
        };
        for (int r = 0; r < 3; r++) {
            for (int c = 0; c < 3; c++) {
                v.to_world[r][c] = inv[r][c] / det;
            }
        }
    }

    // Where a part of the camera at origin in its view stands in the world, where its view is known for the frame: the
    // camera set up once since the frame before's first part (a camera set up twice draws two views, Bobsled Run's).
    bool world_place(uint32_t camera, const float origin[3], int32_t frame, float place[3]) {
        if (frame != single_view_frame) {
            for (int c = 0; c < CAMERAS; c++) {
                single_view[c] = (views[c].setups == 1);
                views[c].setups = 0;
            }
            single_view_frame = frame;
        }
        if ((camera >= (uint32_t)CAMERAS) || !single_view[camera] || !views[camera].world) {
            return false;
        }
        const View& v = views[camera];
        for (int c = 0; c < 3; c++) {
            place[c] = (origin[0] - v.t[0]) * v.to_world[0][c] + (origin[1] - v.t[1]) * v.to_world[1][c] +
                       (origin[2] - v.t[2]) * v.to_world[2][c];
        }
        return std::isfinite(place[0]) && std::isfinite(place[1]) && std::isfinite(place[2]);
    }

    // Whether a part moved from one origin to the other as far as a blink (a tenth of its distance from the eye or more).
    bool blink_far(const float a[3], const float b[3]) {
        float d = 0.0f;
        float la = 0.0f;
        float lb = 0.0f;
        for (int c = 0; c < 3; c++) {
            d += (a[c] - b[c]) * (a[c] - b[c]);
            la += a[c] * a[c];
            lb += b[c] * b[c];
        }
        return std::sqrt(d) > (BLINK * std::sqrt(std::fmax(la, lb)));
    }

    // Whether a part that moved as far as a blink from one origin to the other came back by it to about its place of the
    // frame before that, however it went on meanwhile (the header says why).
    bool blink_back(const float before[3], const float from[3], const float to[3]) {
        float off = 0.0f;
        float step = 0.0f;
        for (int c = 0; c < 3; c++) {
            off += (to[c] - before[c]) * (to[c] - before[c]);
            step += (to[c] - from[c]) * (to[c] - from[c]);
        }
        return blink_far(from, to) && (off <= (BLINK_BACK * BLINK_BACK * step));
    }

    // The copy's number (the header says how it is chosen), or -1 where the part's 32 are all drawn in the frame.
    // place is where it stands in the world, where world says its camera's view is known (world_place).
    // rank is the how-manyth copy its walk queued it as (NO_RANK where it wasn't walked).
    int32_t copy_number(uint32_t part_id, const float origin[3], bool world, const float place[3], uint8_t rank,
                        int32_t frame) {
        copy_blinked = false;
        auto found = copies.find(part_id);
        if (found == copies.end()) {
            found = copies.emplace(part_id, Copies{}).first;
            found->second.frame = frame - 2;
            found->second.walked = 1;
        }
        Copies& c = found->second;
        if (c.frame != frame) {
            bool last = (c.frame == (frame - 1));
            c.had = last ? c.taken : 0;
            c.had_stepped = last ? c.stepped : 0;
            for (int i = 0; i < COPIES; i++) {
                c.before[i] = c.now[i];
            }
            c.taken = 0;
            c.stepped = 0;
            c.frame = frame;
        }
        int32_t best = -1;
        bool matched = false;
        // The copy of the frame before its step is taken from, or -1 for none (a step of 0, not stepped).
        int32_t from = -1;
        if ((c.walked <= 1) && ((c.had & (c.had - 1u)) == 0)) {
            // A part drawn once, as it was the frame before: the number it had, unless it moved a tenth of its distance
            // from the eye or more both from where it was and from where its step of the frame before goes on to, and
            // its distance from the eye changed (a block that breaks and is put away), so it isn't drawn between. A
            // camera that flies moves it steadily, one that turns about its eye keeps its distance, and one first drawn
            // the frame before has no step to tell a blink from.
            int32_t one = -1;
            for (int i = 0; i < COPIES; i++) {
                one = (c.had == (1u << i)) ? i : one;
            }
            // Its step is taken from its one copy either way: it is that part, and a near part that got a number of its
            // own as the camera set off would otherwise go on getting one every frame of the flight.
            from = ((one >= 0) && !(c.taken & (1u << one))) ? one : -1;
            if (from >= 0) {
                const Copy& was = c.before[from];
                bool stepped = (c.had_stepped & (1u << from)) != 0;
                float to[3];
                float was_reach = 0.0f;
                float reach = 0.0f;
                for (int k = 0; k < 3; k++) {
                    to[k] = was.origin[k] + (stepped ? was.step[k] : 0.0f);
                    was_reach += was.origin[k] * was.origin[k];
                    reach += origin[k] * origin[k];
                }
                was_reach = std::sqrt(was_reach);
                reach = std::sqrt(reach);
                bool same_distance = std::fabs(reach - was_reach) < (SAME_DISTANCE * std::fmax(reach, was_reach));
                matched = !stepped || same_distance || !blink_far(was.origin, origin) || !blink_far(to, origin);
            }
            // One that seemed to blink keeps its number all the same, drawn at its own matrix unless its camera flew
            // (mp_model_push): a camera that sets off from rest moves its near parts that far in its first frame.
            copy_blinked = (from >= 0) && !matched;
            best = from;
        }
        else {
            float reach = 0.0f;
            for (int k = 0; k < 3; k++) {
                reach += origin[k] * origin[k];
            }
            reach = std::sqrt(reach);
            float best_share = 0.0f;
            // Where its walk queued as many copies as the frame before drew, the copy of its rank then, within reach,
            // before a nearer one (the header says why).
            int32_t had_count = 0;
            for (int i = 0; i < COPIES; i++) {
                had_count += (c.had >> i) & 1;
            }
            bool by_rank = (rank != NO_RANK) && (had_count == c.walked);
            bool rank_hit = false;
            for (int i = 0; i < COPIES; i++) {
                if (!(c.had & (1u << i)) || (c.taken & (1u << i))) {
                    continue;
                }
                // In the world where both frames' views are known, so a camera that moves or turns moves no copy at
                // rest, and in the camera's view otherwise; from where its step goes on to, or from where it was.
                const Copy& was = c.before[i];
                const bool in_world = world && was.world;
                const float* at = in_world ? place : origin;
                const float* there = in_world ? was.place : was.origin;
                const float* step = in_world ? was.place_step : was.step;
                bool stepped = (c.had_stepped & (1u << i)) != 0;
                float d = 0.0f;
                float still = 0.0f;
                for (int k = 0; k < 3; k++) {
                    float to = there[k] + (stepped ? step[k] : 0.0f);
                    d += (at[k] - to) * (at[k] - to);
                    still += (at[k] - there[k]) * (at[k] - there[k]);
                }
                float share = std::sqrt(std::fmin(d, still)) / ((stepped ? COPY_NEAR : COPY_NEW) * reach + 0.01f);
                bool ranked = by_rank && (was.rank == rank);
                if ((share <= 1.0f) && !rank_hit && (ranked || (best < 0) || (share < best_share))) {
                    best = i;
                    best_share = share;
                    rank_hit = ranked;
                }
            }
            matched = best >= 0;
            from = best;
        }
        // One no copy had the frame before, so a copy still to come can have its own, or else any left.
        for (int i = 0; (best < 0) && (i < COPIES); i++) {
            if (!((c.taken | c.had) & (1u << i))) {
                best = i;
            }
        }
        for (int i = 0; (best < 0) && (i < COPIES); i++) {
            if (!(c.taken & (1u << i))) {
                best = i;
            }
        }
        if (best >= 0) {
            c.taken |= 1u << best;
            const bool world_step = world && (from >= 0) && c.before[from].world;
            for (int k = 0; k < 3; k++) {
                c.now[best].step[k] = (from >= 0) ? (origin[k] - c.before[from].origin[k]) : 0.0f;
                c.now[best].origin[k] = origin[k];
                c.now[best].place_step[k] = world_step ? (place[k] - c.before[from].place[k]) : 0.0f;
                c.now[best].place[k] = world ? place[k] : 0.0f;
            }
            c.now[best].world = world;
            c.now[best].rank = rank;
            c.stepped |= (from >= 0) ? (1u << best) : 0u;
        }
        return best;
    }

    // Whether a part's step from was to origin is a hundredth of its distance from the eye or more (TAKING).
    bool took_far(const float was[3], const float origin[3]) {
        float d = 0.0f;
        float reach = 0.0f;
        for (int c = 0; c < 3; c++) {
            d += (origin[c] - was[c]) * (origin[c] - was[c]);
            reach += origin[c] * origin[c];
        }
        return d >= (TAKING * TAKING * reach);
    }

    // Whether a part, at origin in this frame, stands where another part of its camera stood in the frame before
    // (one place, as same_place says): the game swapped the two, or moved it onto the other's place. Not where the
    // other still stands (the header says why): drawn in this frame already, at its place of the frame before; not
    // drawn yet, at its place of the frame before that too, so it stood still into the frame before.
    bool took_place(uint32_t id, const float origin[3], int32_t frame) {
        uint32_t camera = camera_of(id);
        for (const auto& [other, was] : seen) {
            if ((other == id) || (camera_of(other) != camera)) {
                continue;
            }
            const float* there = nullptr;
            bool stands = false;
            if (was.frame == frame - 1) {
                there = was.origin;
                stands = (was.before_frame == frame - 2) && same_place(was.before, was.origin, NEW_PLACE);
            } else if ((was.frame == frame) && (was.before_frame == frame - 1)) {
                there = was.before;
                stands = same_place(was.origin, was.before, NEW_PLACE);
            }
            if ((there != nullptr) && !stands && same_place(there, origin)) {
                return true;
            }
        }
        return false;
    }

    // Whether a part that passed the eye in a frame went with a part of another model of its camera that didn't (the
    // header says why): in that part's step into this frame, where it was drawn in this frame already, or else into the
    // frame before, this part's place off it turned as that part did, to within a hundredth of how far apart they are.
    // was is this part's own of the frame before, origin its place now.
    bool went_with(uint32_t id, const Seen& was, const float origin[3], int32_t frame) {
        uint32_t camera = camera_of(id);
        for (const auto& [other, by] : seen) {
            if ((other == id) || (camera_of(other) != camera) || ((other >> MODEL_SHIFT) == (id >> MODEL_SHIFT)) ||
                ((by.before[2] < 0.0f) != (by.origin[2] < 0.0f))) {
                continue;
            }
            const float* from = nullptr;
            const float* to = nullptr;
            if ((by.frame == frame) && (by.before_frame == frame - 1)) {
                from = was.origin;
                to = origin;
            }
            else if ((by.frame == frame - 1) && (by.before_frame == frame - 2) && (was.before_frame == frame - 2)) {
                from = was.before;
                to = was.origin;
            }
            else {
                continue;
            }
            float off = 0.0f;
            float apart = 0.0f;
            for (int c = 0; c < 3; c++) {
                float turned = 0.0f;
                for (int r = 0; r < 3; r++) {
                    float t = by.before_pose.axes[0][r] * by.pose.axes[0][c] +
                              by.before_pose.axes[1][r] * by.pose.axes[1][c] +
                              by.before_pose.axes[2][r] * by.pose.axes[2][c];
                    turned += (from[r] - by.before[r]) * t;
                }
                float now = to[c] - by.origin[c];
                off += (turned - now) * (turned - now);
                apart += now * now;
            }
            if (std::isfinite(off) && (off <= ((WENT_WITH * WENT_WITH * apart) + 1.0f))) {
                return true;
            }
        }
        return false;
    }

    // Whether a part of the model loaded again, at origin and pose now, goes on from a copy of the same part of the
    // slot's model of the frame before (part_id, with no copy's number): within a fiftieth of its distance from the eye
    // of where that copy's step goes on to, and turned less than 75 degrees from it, the same side out.
    bool goes_on(uint32_t part_id, const Pose& now, const float origin[3], int32_t frame) {
        auto found = copies.find(part_id);
        if ((found == copies.end()) || (found->second.frame != frame - 1) || (now.sign == 0)) {
            return false;
        }
        const Copies& c = found->second;
        float reach = std::sqrt(origin[0] * origin[0] + origin[1] * origin[1] + origin[2] * origin[2]);
        for (int i = 0; i < COPIES; i++) {
            if (!(c.taken & (1u << i))) {
                continue;
            }
            bool stepped = (c.stepped & (1u << i)) != 0;
            float d = 0.0f;
            for (int k = 0; k < 3; k++) {
                float to = c.now[i].origin[k] + (stepped ? c.now[i].step[k] : 0.0f);
                d += (origin[k] - to) * (origin[k] - to);
            }
            if (std::sqrt(d) > (COPY_NEAR * reach + 0.01f)) {
                continue;
            }
            auto was = seen.find(part_id | ((uint32_t)i << COPY_SHIFT));
            float axis[3];
            if ((was != seen.end()) && (was->second.frame == frame - 1) && (was->second.pose.sign == now.sign) &&
                (turn_between(was->second.pose, now, axis) >= TURN_TRACE)) {
                return true;
            }
        }
        return false;
    }

    // How a camera's parts, or a model's, moved in its view since the frame before, where they moved as one: the one turn
    // and step more of the parts queued for the draw made by their own numbers than stood still in it (camera_move,
    // model_move).
    struct SharedMove {
        int32_t frame = -1;
        uint32_t queueing = 0;
        bool known = false;
        float turn[3][3];
        float from[3];
        float to[3];
    };

    // Each model's (and copy's) parts drawn in a frame and in the frame before it, by their IDs (keyed by the bits from
    // COPY_SHIFT up), for went_on_id.
    struct PartsDrawn {
        int32_t frame;
        std::vector<uint32_t> now;
        std::vector<uint32_t> before;
        // The frame dealt_on last looked at the model in, for the parts queued under which numbers, and what it found.
        int32_t dealt_frame = -1;
        uint32_t dealt_queued = 0;
        int32_t dealt = 0;
        // The model's own move (model_move).
        SharedMove move;
    };
    std::unordered_map<uint32_t, PartsDrawn> parts_drawn;

    // The parts of the ID's model (and copy) drawn in the frame, those of the frame before kept.
    PartsDrawn& parts_drawn_of(uint32_t id, int32_t frame) {
        if (parts_drawn.size() > SLOTS * 64) {
            for (auto it = parts_drawn.begin(); it != parts_drawn.end();) {
                it = ((frame - it->second.frame) > 60) ? parts_drawn.erase(it) : std::next(it);
            }
        }
        PartsDrawn& d = parts_drawn[id >> COPY_SHIFT];
        if (d.frame != frame) {
            if (d.frame == frame - 1) {
                d.before.swap(d.now);
            }
            else {
                d.before.clear();
            }
            d.now.clear();
            d.frame = frame;
        }
        return d;
    }

    SharedMove camera_moves[CAMERAS];
    void carried(const SharedMove& move, const float was[3], float to[3]);
    const SharedMove* camera_move(uint8_t* rdram, uint32_t camera, int32_t frame);
    const SharedMove* model_move(uint8_t* rdram, uint32_t id, int32_t place, int32_t frame);

    // How far origin lies from where a move puts a part drawn in the frame before.
    float off_move(const Seen& s, const float origin[3], const SharedMove& move) {
        float to[3];
        carried(move, s.origin, to);
        float d = 0.0f;
        for (int c = 0; c < 3; c++) {
            d += (origin[c] - to[c]) * (origin[c] - to[c]);
        }
        return std::sqrt(d);
    }

    // How far origin lies from where a part drawn in the frame before was, or from where its step into that frame goes
    // on to, or from where the camera's move, where there is one, puts it, whichever is nearest.
    float off_from(const Seen& s, const float origin[3], const SharedMove* move) {
        const bool stepped = s.before_frame == s.frame - 1;
        float was = 0.0f;
        float on = 0.0f;
        for (int c = 0; c < 3; c++) {
            float to = s.origin[c] + (stepped ? (s.origin[c] - s.before[c]) : 0.0f);
            was += (origin[c] - s.origin[c]) * (origin[c] - s.origin[c]);
            on += (origin[c] - to) * (origin[c] - to);
        }
        const float off = std::sqrt(std::fmin(was, on));
        return (move != nullptr) ? std::fmin(off, off_move(s, origin, *move)) : off;
    }

    // A number of the ID's copies neither the frame nor the frame before drew, or the ID where there is none.
    uint32_t spare_copy(uint32_t id, int32_t frame) {
        for (uint32_t c = COPIES - 1; c > 0; c--) {
            uint32_t fresh = (id & ~COPY_BITS) | (c << COPY_SHIFT);
            auto f = seen.find(fresh);
            if ((f == seen.end()) || (f->second.frame < frame - 1)) {
                return fresh;
            }
        }
        return id;
    }

    // The most parts a model may have for dealt_on to look at it.
    constexpr int32_t DEALT_PARTS = 64;

    // How many part numbers on a model's (and copy's) parts were dealt along it since the frame before (the header says
    // why): the turn of its part numbers that brings the parts queued for this draw, at their matrices, nearest where
    // the frame before drew them, each within a blink (a tenth of its distance from the eye), and under half as far in
    // all as no turn does, or under two thirds where no turn leaves a part more than a blink away. 0 where none does, or
    // where its parts in either frame aren't the one run of numbers from 0, one copy each. Found once a frame for each
    // model and slot queued, at the first of its parts that needs it.
    int32_t dealt_on(uint8_t* rdram, uint32_t id, int32_t place, int32_t frame) {
        PartsDrawn& d = parts_drawn_of(id, frame);
        const uint32_t queued_base = queued[place] & ~(uint32_t)(PARTS - 1);
        if ((d.dealt_frame == frame) && (d.dealt_queued == queued_base)) {
            return d.dealt;
        }
        d.dealt_frame = frame;
        d.dealt_queued = queued_base;
        d.dealt = 0;
        const int32_t n = (int32_t)d.before.size();
        if ((n < 2) || (n > DEALT_PARTS)) {
            return 0;
        }
        const uint32_t base = id & ~(uint32_t)(PARTS - 1);
        float was[DEALT_PARTS][3];
        bool had[DEALT_PARTS] = {};
        for (uint32_t other : d.before) {
            const uint32_t k = other & (uint32_t)(PARTS - 1);
            auto it = seen.find(other);
            if (((other & ~(uint32_t)(PARTS - 1)) != base) || (k >= (uint32_t)n) || had[k] || (it == seen.end())) {
                return 0;
            }
            const Seen& w = it->second;
            const float* there = (w.frame == frame - 1) ? w.origin :
                                 (((w.frame == frame) && (w.before_frame == frame - 1)) ? w.before : nullptr);
            if (there == nullptr) {
                return 0;
            }
            std::memcpy(was[k], there, sizeof(was[k]));
            had[k] = true;
        }
        float now[DEALT_PARTS][3];
        bool has[DEALT_PARTS] = {};
        int32_t count = 0;
        for (int32_t q = 0; q < queued_end; q++) {
            if ((queued_at[q].queueing != queueing) || (queued_at[q].mtx == 0) ||
                ((queued[q] & ~(uint32_t)(PARTS - 1)) != queued_base)) {
                continue;
            }
            const uint32_t k = queued[q] & (uint32_t)(PARTS - 1);
            if ((k >= (uint32_t)n) || has[k] || (queued_rank[q] != 0)) {
                return 0;
            }
            for (int c = 0; c < 3; c++) {
                now[k][c] = element(rdram, queued_at[q].mtx, 12 + c);
            }
            has[k] = true;
            count++;
        }
        if (count != n) {
            return 0;
        }
        float none = 0.0f;
        bool none_near = false;
        float best_cost = 0.0f;
        int32_t best = 0;
        for (int32_t turn = 0; turn < n; turn++) {
            float cost = 0.0f;
            bool near = true;
            for (int32_t k = 0; k < n; k++) {
                const float* a = now[k];
                const float* b = was[(k + turn) % n];
                float d2 = 0.0f;
                float r2 = 0.0f;
                for (int c = 0; c < 3; c++) {
                    d2 += (a[c] - b[c]) * (a[c] - b[c]);
                    r2 += a[c] * a[c];
                }
                cost += std::sqrt(d2);
                near = near && (d2 <= (BLINK * BLINK * r2));
            }
            if (turn == 0) {
                none = cost;
                none_near = near;
            }
            else if (near && ((best == 0) || (cost < best_cost))) {
                best = turn;
                best_cost = cost;
            }
        }
        if ((best != 0) && ((best_cost * (none_near ? 2.0f : 1.5f)) < none)) {
            d.dealt = best;
        }
        return d.dealt;
    }

    // A walked part's ID as the part of its model (and copy) it goes on from: its own, but where it lies more than a
    // fiftieth of its distance from the eye off its own way and the game dealt its model's part numbers on along it
    // (dealt_on), the ID of the part number it was dealt from, where that ID is not drawn in this frame yet. Where its
    // own ID was drawn in this frame already, a number of its copies neither frame drew. near_on says whether it lies
    // less than a blink (a tenth of its distance from the eye) off the way of the ID it is given from the frame before.
    uint32_t went_on_id(uint8_t* rdram, uint32_t id, int32_t place, const float origin[3], int32_t frame, bool& near_on) {
        uint32_t chosen = id;
        auto own = seen.find(id);
        const bool own_taken = (own != seen.end()) && (own->second.frame == frame);
        const bool own_before = (own != seen.end()) && (own->second.frame == frame - 1);
        const float reach = std::sqrt(origin[0] * origin[0] + origin[1] * origin[1] + origin[2] * origin[2]);
        const float near = COPY_NEAR * reach + 0.01f;
        float own_off = own_before ? off_from(own->second, origin, nullptr) : -1.0f;
        if (own_off > near) {
            const SharedMove* move = camera_move(rdram, camera_of(id), frame);
            if (move != nullptr) {
                own_off = off_from(own->second, origin, move);
            }
        }
        near_on = own_before && (own_off <= (BLINK * reach));
        if (own_taken || (own_off > near)) {
            const int32_t dealt = dealt_on(rdram, id, place, frame);
            if (dealt != 0) {
                const uint32_t n = (uint32_t)parts_drawn_of(id, frame).before.size();
                const uint32_t from = (id & ~(uint32_t)(PARTS - 1)) | (((id & (uint32_t)(PARTS - 1)) + (uint32_t)dealt) % n);
                auto it = seen.find(from);
                if ((from != id) && (it != seen.end()) && (it->second.frame == frame - 1)) {
                    near_on = true;
                    parts_drawn_of(from, frame).now.push_back(from);
                    return from;
                }
            }
            if (own_taken) {
                chosen = spare_copy(id, frame);
            }
            else if (!near_on) {
                // A part of a model that went as one didn't blink, however far the model went.
                const SharedMove* as_one = model_move(rdram, id, place, frame);
                near_on = (as_one != nullptr) && (off_move(own->second, origin, *as_one) <= (BLINK * reach));
            }
        }
        parts_drawn_of(chosen, frame).now.push_back(chosen);
        return chosen;
    }

    // Each walked model a slot's parts were drawn as (the bits of their IDs from MODEL_SHIFT up: its camera, a slot and
    // a generation): the last frame a slot's parts were, its data and the parts its walk
    // queued. And each camera's slots: the model the slot's parts were last drawn as, in which frame, and the slot's
    // data then (the header says how a slot's parts are drawn as another slot's model).
    struct Followed {
        int32_t frame;
        gpr data;
        uint32_t parts;
        uint32_t parts_sum;
    };
    std::unordered_map<uint32_t, Followed> followed;
    struct Held {
        int32_t frame;
        uint32_t model;
        gpr data;
        uint32_t leaps;
    };
    Held held[CAMERAS][SLOTS];
    // How many times recomp_model_leapt said each slot's model leapt; held keeps how many each camera has drawn.
    uint32_t leaps[SLOTS];

    // How far a part may lie from where a move puts it, at most, to have made it: a hundredth of its distance from the eye.
    constexpr float MOVED_SO = 0.01f;
    // The most parts whose move is weighed as the one all made.
    constexpr size_t MOVES = 32;

    void carried(const SharedMove& move, const float was[3], float to[3]) {
        for (int c = 0; c < 3; c++) {
            to[c] = move.to[c];
            for (int r = 0; r < 3; r++) {
                to[c] += (was[r] - move.from[r]) * move.turn[r][c];
            }
        }
    }

    // Finds the one turn and step most of a camera's queued parts made by their own numbers since the frame before, or
    // most of one model's (model: its parts' IDs but for their part numbers, 0 for all the camera's): more than stood
    // still in the view, and of a model's more than half. Not where the game doesn't say its queued parts' matrices.
    // Found once a draw, at the first of the parts that needs it.
    const SharedMove* shared_move(SharedMove& move, uint8_t* rdram, uint32_t camera, uint32_t model, int32_t frame) {
        if ((move.frame == frame) && (move.queueing == queueing)) {
            return move.known ? &move : nullptr;
        }
        move.frame = frame;
        move.queueing = queueing;
        move.known = false;
        struct Moved {
            float was[3];
            float now[3];
            float reach;
            Pose pose_was;
            Pose pose_now;
        };
        static std::vector<Moved> parts;
        parts.clear();
        size_t still = 0;
        for (int32_t place = 0; place < queued_end; place++) {
            const QueuedAt& at = queued_at[place];
            uint32_t id = queued[place];
            if ((at.queueing != queueing) || (at.mtx == 0) || ((id >> 30) != (ID_BASE >> 30)) ||
                (camera_of(id) != camera) || (queued_rank[place] != 0) ||
                ((model != 0) && ((id & ~(uint32_t)(PARTS - 1)) != model))) {
                continue;
            }
            const uint32_t slot = (id >> MODEL_SHIFT) & (SLOTS - 1);
            const Held& h = held[camera][slot];
            if ((h.data == slot_data[slot]) && (h.frame >= frame - 1)) {
                id = (h.model << MODEL_SHIFT) | (id & ((1u << MODEL_SHIFT) - 1));
            }
            // Its one copy of the frame before, drawn in this one already or not.
            auto by = copies.find(id);
            if (by == copies.end()) {
                continue;
            }
            const uint32_t had = (by->second.frame == frame) ? by->second.had :
                                 ((by->second.frame == frame - 1) ? by->second.taken : 0);
            if ((had == 0) || ((had & (had - 1u)) != 0)) {
                continue;
            }
            uint32_t number = 0;
            while (((had >> number) & 1u) == 0) {
                number++;
            }
            auto it = seen.find(id | (number << COPY_SHIFT));
            if (it == seen.end()) {
                continue;
            }
            const Seen& s = it->second;
            const bool drawn = (s.frame == frame) && (s.before_frame == frame - 1);
            if (!drawn && (s.frame != frame - 1)) {
                continue;
            }
            Moved m;
            m.pose_was = drawn ? s.before_pose : s.pose;
            m.pose_now = pose(rdram, at.mtx);
            if ((m.pose_now.sign == 0) || (m.pose_was.sign != m.pose_now.sign)) {
                continue;
            }
            std::memcpy(m.was, drawn ? s.before : s.origin, sizeof(m.was));
            float reach = 0.0f;
            float apart = 0.0f;
            for (int c = 0; c < 3; c++) {
                m.now[c] = element(rdram, at.mtx, 12 + c);
                reach += m.now[c] * m.now[c];
                apart += (m.now[c] - m.was[c]) * (m.now[c] - m.was[c]);
            }
            m.reach = std::sqrt(reach);
            still += (std::sqrt(apart) <= (MOVED_SO * m.reach)) ? 1 : 0;
            parts.push_back(m);
        }
        size_t most = std::max<size_t>(still, (model != 0) ? (parts.size() / 2) : 1);
        const size_t stride = (parts.size() + MOVES - 1) / MOVES;
        for (size_t i = 0; (i < parts.size()) && ((model != 0) || ((most * 2) <= parts.size())); i += stride) {
            const Moved& by = parts[i];
            SharedMove tried;
            for (int r = 0; r < 3; r++) {
                tried.from[r] = by.was[r];
                tried.to[r] = by.now[r];
                for (int c = 0; c < 3; c++) {
                    tried.turn[r][c] = by.pose_was.axes[0][r] * by.pose_now.axes[0][c] +
                                       by.pose_was.axes[1][r] * by.pose_now.axes[1][c] +
                                       by.pose_was.axes[2][r] * by.pose_now.axes[2][c];
                }
            }
            size_t made = 0;
            for (const Moved& m : parts) {
                float to[3];
                carried(tried, m.was, to);
                float d = 0.0f;
                for (int c = 0; c < 3; c++) {
                    d += (m.now[c] - to[c]) * (m.now[c] - to[c]);
                }
                made += (std::sqrt(d) <= (MOVED_SO * m.reach)) ? 1 : 0;
            }
            if (made > most) {
                most = made;
                std::memcpy(move.turn, tried.turn, sizeof(move.turn));
                std::memcpy(move.from, tried.from, sizeof(move.from));
                std::memcpy(move.to, tried.to, sizeof(move.to));
                move.known = true;
            }
        }
        return move.known ? &move : nullptr;
    }

    // The camera's move, or null where it stood still. A camera that slides moves every part at rest alike in its view,
    // often as far as another part of its model lay: only what a part moved besides tells that the game drew it in
    // another order (the header says how).
    const SharedMove* camera_move(uint8_t* rdram, uint32_t camera, int32_t frame) {
        return (camera < (uint32_t)CAMERAS) ? shared_move(camera_moves[camera], rdram, camera, 0, frame) : nullptr;
    }

    // The move of the model queued at a place, whose part goes on as id, or null where its parts didn't move as one: a
    // character that jumps takes each part as far as another of its parts lay.
    const SharedMove* model_move(uint8_t* rdram, uint32_t id, int32_t place, int32_t frame) {
        return shared_move(parts_drawn_of(id, frame).move, rdram, camera_of(id),
                           queued[place] & ~(uint32_t)(PARTS - 1), frame);
    }

    // How far a part lies from where the nearest copy of it (part_id, with no copy's number) drawn in the frame before
    // goes on to by its step, or from where that copy was, whichever is nearer (as copy_number weighs a copy), a share of
    // its distance from the eye, or -1 where it wasn't drawn then; and, where asked, that copy's step as a share of the
    // same, or -1 where it had none (it was first drawn in the frame before). A copy's step is taken from the copy it
    // went on from, which for a slot that took another's model (followed_id) is that other slot's part, a step as long
    // as they lie apart: Mario Party 3's Awful Tower drops its blocks into the tower side by side, a slot each, 150
    // units apart at 12000 from the eye, within COPY_NEAR of each other. Once one took its neighbour's model, its own
    // lay a step that long off its way the next frame and it took its neighbour's again, the neighbour a new one, game
    // frame after game frame, so the neighbour was paired with nothing and stepped at the game's frame rate for half a
    // second (n64hub/mario-party-3-recomp#387). From where it was, it lies its own fall of the frame before off.
    // Nor does a camera's move (camera_move) put one off its way.
    float off_its_way(uint8_t* rdram, uint32_t part_id, const float origin[3], int32_t frame, float* stride = nullptr) {
        if (stride != nullptr) {
            *stride = -1.0f;
        }
        auto found = copies.find(part_id);
        if ((found == copies.end()) || (found->second.frame != frame - 1)) {
            return -1.0f;
        }
        const Copies& c = found->second;
        float reach = std::sqrt(origin[0] * origin[0] + origin[1] * origin[1] + origin[2] * origin[2]);
        float nearest = -1.0f;
        const SharedMove* move = camera_move(rdram, camera_of(part_id), frame);
        for (int i = 0; i < COPIES; i++) {
            if (!(c.taken & (1u << i))) {
                continue;
            }
            bool stepped = (c.stepped & (1u << i)) != 0;
            float d = 0.0f;
            float still = 0.0f;
            float s = 0.0f;
            for (int k = 0; k < 3; k++) {
                float to = c.now[i].origin[k] + (stepped ? c.now[i].step[k] : 0.0f);
                d += (origin[k] - to) * (origin[k] - to);
                still += (origin[k] - c.now[i].origin[k]) * (origin[k] - c.now[i].origin[k]);
                s += c.now[i].step[k] * c.now[i].step[k];
            }
            if (move != nullptr) {
                float to[3];
                carried(*move, c.now[i].origin, to);
                float went = 0.0f;
                for (int k = 0; k < 3; k++) {
                    went += (origin[k] - to[k]) * (origin[k] - to[k]);
                }
                still = std::fmin(still, went);
            }
            d = std::sqrt(std::fmin(d, still)) / std::fmax(reach, 1e-6f);
            if (std::isfinite(d) && ((nearest < 0.0f) || (d < nearest))) {
                nearest = d;
                if (stride != nullptr) {
                    *stride = stepped ? (std::sqrt(s) / std::fmax(reach, 1e-6f)) : -1.0f;
                }
            }
        }
        return nearest;
    }

    // Whether two slots look alike to the walk: their last walks queued as many parts, of the same numbers.
    bool looks_alike(uint32_t a, uint32_t b) {
        return (slot_parts[a] != 0) && (slot_parts[a] == slot_parts[b]) && (slot_parts_sum[a] == slot_parts_sum[b]);
    }

    // Whether a slot's part of the draw going on, not drawn yet, goes on from the model (part_id, with no copy's
    // number): where its walk queued it, its matrix within COPY_NEAR of the model's way. NOT_QUEUED where its walk
    // queued nothing for the draw, UNKNOWN where the game doesn't say the matrix.
    enum GoesOn { NOT_QUEUED, UNKNOWN, ELSEWHERE, GOES_ON };
    GoesOn queued_goes_on(uint8_t* rdram, uint32_t slot, uint32_t part_id, int32_t frame) {
        const uint32_t camera = camera_of(part_id);
        if (slot_queued[camera][slot] != queueing) {
            return NOT_QUEUED;
        }
        constexpr uint32_t PART_BITS = PARTS - 1;
        GoesOn result = UNKNOWN;
        for (int32_t place = 0; place < queued_end; place++) {
            const QueuedAt& at = queued_at[place];
            const uint32_t id = queued[place];
            if ((at.queueing != queueing) || (at.mtx == 0) || ((id >> 30) != (ID_BASE >> 30)) ||
                (camera_of(id) != camera) || (((id >> MODEL_SHIFT) & (SLOTS - 1)) != slot) ||
                (((id ^ part_id) & PART_BITS) != 0)) {
                continue;
            }
            float origin[3];
            for (int k = 0; k < 3; k++) {
                origin[k] = element(rdram, at.mtx, 12 + k);
            }
            float off = off_its_way(rdram, part_id, origin, frame);
            if ((off >= 0.0f) && (off <= COPY_NEAR)) {
                return GOES_ON;
            }
            result = ELSEWHERE;
        }
        return result;
    }

    // Whether another slot of the same data, queued for the same draw and not drawn yet, goes on from a model (part_id,
    // with no copy's number) that a slot's part lies off by off: where its same part, by the matrix its game says, lies
    // within COPY_NEAR of the model's way and less than a quarter as far off it (CLAIMING), and no nearer to the way of
    // another of that data's models (the header says why). off is a share of the distance from the eye (off_its_way).
    bool claimed(uint8_t* rdram, uint32_t slot, uint32_t part_id, float off, int32_t frame) {
        constexpr uint32_t MODEL_BITS = ~0u << MODEL_SHIFT;
        constexpr uint32_t PART_BITS = PARTS - 1;
        const uint32_t camera = camera_of(part_id);
        const uint32_t model = part_id >> MODEL_SHIFT;
        if (off <= NEW_PLACE) {
            return false;
        }
        for (int32_t place = 0; place < queued_end; place++) {
            const QueuedAt& at = queued_at[place];
            const uint32_t id = queued[place];
            if ((at.queueing != queueing) || (at.mtx == 0) || ((id >> 30) != (ID_BASE >> 30)) ||
                (camera_of(id) != camera) || (((id ^ part_id) & PART_BITS) != 0)) {
                continue;
            }
            const uint32_t other = (id >> MODEL_SHIFT) & (SLOTS - 1);
            if ((other == slot) || (slot_data[other] != slot_data[slot]) || (held[camera][other].frame == frame)) {
                continue;
            }
            float origin[3];
            for (int k = 0; k < 3; k++) {
                origin[k] = element(rdram, at.mtx, 12 + k);
            }
            const float its = off_its_way(rdram, part_id, origin, frame);
            if ((its < 0.0f) || (its > COPY_NEAR) || (its >= CLAIMING * off)) {
                continue;
            }
            bool elsewhere = false;
            for (auto it = followed.begin(); !elsewhere && (it != followed.end()); ++it) {
                if ((it->first == model) || (it->second.data != slot_data[slot]) || (it->second.frame != frame - 1) ||
                    (camera_of(it->first << MODEL_SHIFT) != camera)) {
                    continue;
                }
                const float there =
                    off_its_way(rdram, (part_id & ~MODEL_BITS) | (it->first << MODEL_SHIFT), origin, frame);
                elsewhere = (there >= 0.0f) && (there <= its);
            }
            if (!elsewhere) {
                return true;
            }
        }
        return false;
    }

    // Whether a slot's first part drawn in this frame, at origin, went with its camera from a copy of it (part_id, with
    // no copy's number) drawn in the frame before: whether a part of another slot, queued for the same draw and drawn
    // once in the frame before, turned that copy's place off it as it turned itself, to within a hundredth of how far
    // apart they are (went_with's) and a quarter of the copy's step. A slot whose data another holds too is no witness,
    // as the slots of one data can move on together, each to the next one's place. None where the game doesn't say its
    // queued parts' matrices.
    bool went_with_queue(uint8_t* rdram, uint32_t part_id, const float origin[3], int32_t frame) {
        auto found = copies.find(part_id);
        if ((found == copies.end()) || (found->second.frame != frame - 1)) {
            return false;
        }
        const Copies& c = found->second;
        const uint32_t camera = camera_of(part_id);
        for (int32_t place = 0; place < queued_end; place++) {
            const QueuedAt& at = queued_at[place];
            const uint32_t id = queued[place];
            if ((at.queueing != queueing) || (at.mtx == 0) || !at.witness || ((id >> 30) != (ID_BASE >> 30)) ||
                (camera_of(id) != camera)) {
                continue;
            }
            const uint32_t slot = (id >> MODEL_SHIFT) & (SLOTS - 1);
            const Held& h = held[camera][slot];
            if ((h.data != slot_data[slot]) || (h.data == slot_data[(part_id >> MODEL_SHIFT) & (SLOTS - 1)])) {
                continue;
            }
            // Its one copy of the frame before, drawn in this one already or not.
            const uint32_t other = (h.model << MODEL_SHIFT) | (id & ((1u << MODEL_SHIFT) - 1));
            auto by_copies = copies.find(other);
            if (by_copies == copies.end()) {
                continue;
            }
            const Copies& b = by_copies->second;
            const uint32_t had = (b.frame == frame) ? b.had : ((b.frame == frame - 1) ? b.taken : 0);
            if ((had == 0) || ((had & (had - 1u)) != 0)) {
                continue;
            }
            uint32_t number = 0;
            while (((had >> number) & 1u) == 0) {
                number++;
            }
            auto by = seen.find(other | (number << COPY_SHIFT));
            if (by == seen.end()) {
                continue;
            }
            const Seen& was = by->second;
            const bool drawn = (was.frame == frame) && (was.before_frame == frame - 1);
            if (!drawn && (was.frame != frame - 1)) {
                continue;
            }
            const Pose& pose_was = drawn ? was.before_pose : was.pose;
            const float* was_at = drawn ? was.before : was.origin;
            const Pose pose_now = pose(rdram, at.mtx);
            if ((pose_now.sign == 0) || (pose_was.sign != pose_now.sign)) {
                continue;
            }
            float now_at[3];
            for (int k = 0; k < 3; k++) {
                now_at[k] = element(rdram, at.mtx, 12 + k);
            }
            bool went = false;
            for (int i = 0; !went && (i < COPIES); i++) {
                if ((c.taken & (1u << i)) == 0) {
                    continue;
                }
                float off = 0.0f;
                float apart = 0.0f;
                float step = 0.0f;
                for (int k = 0; k < 3; k++) {
                    float turned = 0.0f;
                    for (int r = 0; r < 3; r++) {
                        float t = pose_was.axes[0][r] * pose_now.axes[0][k] + pose_was.axes[1][r] * pose_now.axes[1][k] +
                                  pose_was.axes[2][r] * pose_now.axes[2][k];
                        turned += (c.now[i].origin[r] - was_at[r]) * t;
                    }
                    float now = origin[k] - now_at[k];
                    off += (turned - now) * (turned - now);
                    apart += now * now;
                    step += (origin[k] - c.now[i].origin[k]) * (origin[k] - c.now[i].origin[k]);
                }
                went = std::isfinite(off) && (off <= ((WENT_WITH * WENT_WITH * apart) + 1.0f)) &&
                       (off <= (WENT_STEP * WENT_STEP * step));
            }
            if (!went) {
                continue;
            }
            bool shared = false;
            for (int32_t s = 0; !shared && (s < SLOTS); s++) {
                shared = (s != (int32_t)slot) && (held[camera][s].data == h.data) && (held[camera][s].frame >= frame - 1);
            }
            if (!shared) {
                return true;
            }
        }
        return false;
    }

    // A walked part's ID as the model its slot's parts are drawn as in this frame, chosen at the slot's first part drawn
    // in it (the header says how): the model they were drawn as in the frame before, where that part goes on from its
    // copy there, or all of them do by a deal of their numbers (dealt_on), and no other slot took that model yet; or else
    // that of another slot of its camera with its data drawn in the frame before, not taken yet, whose same part it goes
    // on from, neither of them where a slot still to be drawn goes on from it far more closely (claimed); or else that of
    // one that looks alike, whose slot left it (the header says why); or else, where it leapt off its way or its model
    // was taken, or is another slot's that goes on with it, a model neither frame drew; or else the one it had.
    uint32_t followed_id(uint8_t* rdram, uint32_t id, int32_t place, const float origin[3], int32_t frame) {
        constexpr uint32_t MODEL_BITS = ~0u << MODEL_SHIFT;
        constexpr uint32_t GENERATION_BITS = (GENERATIONS - 1) << (GENERATION_SHIFT - MODEL_SHIFT);
        uint32_t camera = camera_of(id);
        uint32_t slot = (id >> MODEL_SHIFT) & (SLOTS - 1);
        gpr data = slot_data[slot];
        Held& h = held[camera][slot];
        if (h.frame != frame) {
            if (followed.size() > SLOTS * 64) {
                for (auto it = followed.begin(); it != followed.end();) {
                    it = ((frame - it->second.frame) > 60) ? followed.erase(it) : std::next(it);
                }
            }
            uint32_t natural = id >> MODEL_SHIFT;
            uint32_t own = ((h.frame == frame - 1) && (h.data == data)) ? h.model : natural;
            auto part_of = [&](uint32_t model) { return (id & ~MODEL_BITS) | (model << MODEL_SHIFT); };
            auto mine = followed.find(own);
            bool own_free = (mine == followed.end()) || (mine->second.frame != frame);
            // The slot whose parts were drawn as a model in the frame before and aren't drawn yet in this one, or -1.
            auto holder = [&](uint32_t of) {
                for (int32_t s = 0; s < SLOTS; s++) {
                    if ((held[camera][s].frame == frame - 1) && (held[camera][s].model == of)) {
                        return s;
                    }
                }
                return -1;
            };
            if (own_free && (h.frame != frame - 1) && (mine != followed.end()) && (mine->second.frame == frame - 1) &&
                (mine->second.data != data)) {
                // Another slot, of other data, was drawn as this one's in the frame before, this one not: it keeps it
                // where it goes on with it.
                int32_t s = holder(own);
                if (s >= 0) {
                    GoesOn on = queued_goes_on(rdram, (uint32_t)s, part_of(own), frame);
                    own_free = (on == NOT_QUEUED) || (on == ELSEWHERE);
                }
            }
            float own_stride = -1.0f;
            float own_off = own_free ? off_its_way(rdram, part_of(own), origin, frame, &own_stride) : -1.0f;
            uint32_t model = own;
            const bool leapt = (h.frame == frame - 1) && (h.leaps != leaps[slot]);
            const bool went = !leapt && own_free && (own_off > COPY_NEAR) &&
                              ((dealt_on(rdram, part_of(own), place, frame) != 0) ||
                               went_with_queue(rdram, part_of(own), origin, frame));
            // Its own left to another slot that goes on with it, this one drawn at another's place.
            if (!leapt && !went && own_free && (own_off >= 0.0f) &&
                claimed(rdram, slot, part_of(own), own_off, frame)) {
                own_free = false;
            }
            if (leapt || (!went && (!own_free || (own_off < 0.0f) || (own_off > COPY_NEAR)))) {
                // The nearest other, of the lowest number where two lie as near.
                uint32_t best = 0;
                float best_off = 0.0f;
                bool shared = false;
                bool alike = false;
                for (const auto& [other, f] : followed) {
                    if (leapt || (other == own) || (f.data != data) || (f.frame < frame - 1) ||
                        (camera_of(other << MODEL_SHIFT) != camera)) {
                        continue;
                    }
                    shared = true;
                    float off = (f.frame == frame - 1) ? off_its_way(rdram, part_of(other), origin, frame) : -1.0f;
                    if ((off >= 0.0f) && (off <= COPY_NEAR) &&
                        ((best == 0) || (off < best_off) || ((off == best_off) && (other < best))) &&
                        !claimed(rdram, slot, part_of(other), off, frame)) {
                        best = other;
                        best_off = off;
                    }
                }
                // Or else the nearest that looks alike, of other data, that its slot left: it isn't drawn in this frame,
                // or elsewhere. One drawn through no slot in the frame before may be new, and goes on from it only where
                // it lies off its way by less than its step was long.
                const bool others_off = leapt || (scroll_of(id) != nullptr);
                for (auto it = followed.begin(); (best == 0 || alike) && !others_off && (it != followed.end()); ++it) {
                    const auto& [other, f] = *it;
                    if ((other == own) || (f.data == data) || (f.frame != frame - 1) ||
                        (camera_of(other << MODEL_SHIFT) != camera) || (f.parts != slot_parts[slot]) ||
                        (f.parts_sum != slot_parts_sum[slot]) || (scroll_of(part_of(other)) != nullptr)) {
                        continue;
                    }
                    float stride = -1.0f;
                    float off = off_its_way(rdram, part_of(other), origin, frame, &stride);
                    if ((off < 0.0f) || (off > COPY_NEAR) ||
                        ((h.frame != frame - 1) && (off > std::fmax(stride, 0.0f))) ||
                        ((best != 0) && ((off > best_off) || ((off == best_off) && (other > best))))) {
                        continue;
                    }
                    int32_t s = holder(other);
                    GoesOn on = (s < 0) ? NOT_QUEUED : queued_goes_on(rdram, (uint32_t)s, part_of(other), frame);
                    if ((on == NOT_QUEUED) || (on == ELSEWHERE)) {
                        best = other;
                        best_off = off;
                        alike = true;
                    }
                }
                // And its own is left to a slot that looks alike and goes on from it, off its own way, too.
                for (int32_t s = 0; (best == 0) && !leapt && own_free && (own_off > COPY_NEAR) && (s < SLOTS); s++) {
                    const Held& o = held[camera][s];
                    if ((s == (int32_t)slot) || (o.frame == frame) || (slot_data[s] == data) ||
                        !looks_alike((uint32_t)s, slot) ||
                        (queued_goes_on(rdram, (uint32_t)s, part_of(own), frame) != GOES_ON)) {
                        continue;
                    }
                    const bool drawn = (o.frame == frame - 1) && (o.data == slot_data[s]);
                    own_free = drawn && (queued_goes_on(rdram, (uint32_t)s, part_of(o.model), frame) == GOES_ON);
                }
                if (best != 0) {
                    model = best;
                }
                else if (leapt || !own_free ||
                         (shared && (own_stride >= 0.0f) && (own_off >= (own_stride + LEAPING)))) {
                    // Its own slot's, of a generation neither frame drew; the one it had where all eight were. It leapt
                    // where it lies off its way by a twentieth of its distance from the eye more than its step of the
                    // frame before was long, and where its copy had a step (the header says why).
                    for (uint32_t g = 1; g <= GENERATIONS; g++) {
                        uint32_t fresh = (natural & ~GENERATION_BITS) |
                                         (((natural >> (GENERATION_SHIFT - MODEL_SHIFT)) + g) % GENERATIONS)
                                             << (GENERATION_SHIFT - MODEL_SHIFT);
                        auto drawn = followed.find(fresh);
                        if ((drawn == followed.end()) || (drawn->second.frame < frame - 1)) {
                            model = fresh;
                            break;
                        }
                    }
                }
            }
            h = Held{ frame, model, data, leaps[slot] };
            followed[model] = Followed{ frame, data, slot_parts[slot], slot_parts_sum[slot] };
            if (model != natural) {
                // Its copies counted as its walk queued them (mp_model_queued), under the ID it had.
                auto walked = copies.find(id);
                if (walked != copies.end()) {
                    Copies& c = copies[part_of(model)];
                    c.walk = walked->second.walk;
                    c.walked = walked->second.walked;
                }
            }
        }
        return (id & ~MODEL_BITS) | (h.model << MODEL_SHIFT);
    }

    // A walked part's ID with its slot's generation: the one it had before its data changed where the slot's first
    // part drawn since tells it is the same model loaded again (the header says how), the new one otherwise.
    uint32_t reloaded_id(uint32_t id, const Pose& now, const float origin[3], int32_t frame) {
        constexpr uint32_t GENERATION_BITS = (GENERATIONS - 1) << GENERATION_SHIFT;
        uint32_t slot = (id >> MODEL_SHIFT) & (SLOTS - 1);
        Reloaded& r = reloaded[slot];
        uint32_t generation = (id & GENERATION_BITS) >> GENERATION_SHIFT;
        if (r.pending && (generation == (r.new_generation & (GENERATIONS - 1)))) {
            r.pending = false;
            uint32_t old_id = (id & ~GENERATION_BITS) | ((r.generation & (GENERATIONS - 1)) << GENERATION_SHIFT);
            if ((r.parts == slot_parts[slot]) && (r.parts_sum == slot_parts_sum[slot]) &&
                goes_on(old_id, now, origin, frame)) {
                slot_generation[slot] = r.generation;
                r.frame = frame;
            }
            else {
                r.frame = frame - 1;
            }
        }
        if ((r.frame == frame) && (generation == (r.new_generation & (GENERATIONS - 1)))) {
            return (id & ~GENERATION_BITS) | ((r.generation & (GENERATIONS - 1)) << GENERATION_SHIFT);
        }
        return id;
    }

    // A part's body: the first part of its model, drawn before it in the frame and in the frame before, that turned 75
    // degrees at most between them. None for the first part itself.
    const Seen* body_of(uint32_t id, int32_t frame) {
        uint32_t first = (id >> COPY_SHIFT) << COPY_SHIFT;
        auto it = (first != id) ? seen.find(first) : seen.end();
        if ((it == seen.end()) || (it->second.frame != frame) || (it->second.before_frame != frame - 1) ||
            (it->second.pose.sign == 0) || (it->second.pose.sign != it->second.before_pose.sign)) {
            return nullptr;
        }
        float axis[3];
        return (turn_between(it->second.before_pose, it->second.pose, axis) >= TURN_TRACE) ? &it->second : nullptr;
    }

    // A part's body where its model draws it after the part (the header says how): its first part as the frame before
    // drew it, not drawn in this one yet. None for the first part itself.
    const Seen* body_to_come(uint32_t id, int32_t frame) {
        uint32_t first = (id >> COPY_SHIFT) << COPY_SHIFT;
        auto it = (first != id) ? seen.find(first) : seen.end();
        return ((it != seen.end()) && (it->second.frame == frame - 1) && (it->second.pose.sign != 0)) ? &it->second :
                                                                                                         nullptr;
    }

    // The way to a part from its body's origin as the body sees it, a unit long. None within a unit of it, where the way
    // is the matrix's rounding.
    bool way_from_body(const float origin[3], const float body_origin[3], const Pose& body, float way[3]) {
        float length = 0.0f;
        for (int r = 0; r < 3; r++) {
            way[r] = 0.0f;
            for (int c = 0; c < 3; c++) {
                way[r] += (origin[c] - body_origin[c]) * body.axes[r][c];
            }
            length += way[r] * way[r];
        }
        length = std::sqrt(length);
        if (!(length >= 1.0f)) {
            way[0] = way[1] = way[2] = 0.0f;
            return false;
        }
        for (int r = 0; r < 3; r++) {
            way[r] /= length;
        }
        return true;
    }

    // A body drawn after its copy's other parts, its model not known for a figure yet: known for one now where a part
    // drawn before it moved against it since it came. Whether it is, and one of those is held for turning too far (the
    // header says why).
    bool far_limb_drawn(uint32_t id, const float origin[3], const Pose& now, int32_t frame) {
        auto model = models_seen.find(id >> MODEL_SHIFT);
        if ((placed_frame != frame) || (model == models_seen.end()) || (now.sign == 0)) {
            return false;
        }
        bool figure = false;
        bool held = false;
        for (size_t i = 0; i < placed_count; i++) {
            const Placed& part = placed[i];
            auto it = ((part.id >> COPY_SHIFT) == (id >> COPY_SHIFT)) ? seen.find(part.id) : seen.end();
            if ((part.id == id) || part.course || (it == seen.end()) || (it->second.frame != frame)) {
                continue;
            }
            held = held || (part.own && it->second.turned_over);
            const float* stood = it->second.stood;
            float way[3];
            if (((stood[0] == 0.0f) && (stood[1] == 0.0f) && (stood[2] == 0.0f)) ||
                !way_from_body(it->second.origin, origin, now, way)) {
                continue;
            }
            float off = 0.0f;
            for (int c = 0; c < 3; c++) {
                off += (way[c] - stood[c]) * (way[c] - stood[c]);
            }
            figure = figure || (off >= (JOINTED * JOINTED));
        }
        model->second.figure = model->second.figure || figure;
        return figure && held;
    }

    // Whether another model's part, drawn in the frame, turned 10 degrees or more against a part's body, where the part
    // has one (the header says why).
    bool turned_against(uint32_t other, uint32_t id, int32_t frame) {
        const Seen* body = body_of(id, frame);
        auto it = seen.find(other);
        if ((body == nullptr) || (it == seen.end()) || (it->second.frame != frame) ||
            (it->second.before_frame != frame - 1)) {
            return true;
        }
        float axis[3];
        return turn_between(against(it->second.before_pose, body->before_pose), against(it->second.pose, body->pose),
                            axis) < SPIN_TRACE;
    }

    // Whether the ID's matrix is interpolated: unless it collapses or mirrors what it draws and didn't in the frame
    // before, or the other way round, or it turned more than 75 degrees since the frame before, unless that goes on
    // with its turn of the frame before or swings a figure's limb (the header says how), or it passed the eye (the header
    // says how). Whether it blinked back, moved a tenth of its distance from the eye or more since the frame before, back
    // to about its place of the frame before that, goes in blinked: its tag tells whether its camera moved it so.
    // Whether it turned at all since the frame before goes in turned, whether it turned
    // more than 75 degrees, going on with its turn, in went_on, whether it moved 5 units or more since the frame before
    // in moved, whether it jumped (the header says how) in jumped, and whether it turned more than 75 degrees on its
    // way, which is interpolated with its turn at its own (the header says how), in spun.
    // IDs not drawn for a second are forgotten.
    bool interpolated(uint32_t id, const Pose& now, const float origin[3], int32_t frame, bool& paired, bool& turned,
                      bool& went_on, bool& moved, uint8_t& jumped, bool& spun, bool& blinked) {
        if (frame != seen_frame) {
            if (seen.size() > SLOTS * 64) {
                for (auto it = seen.begin(); it != seen.end();) {
                    it = ((frame - it->second.frame) > 60) ? seen.erase(it) : std::next(it);
                }
            }
            seen_frame = frame;
        }
        auto it = seen.find(id);
        paired = (it != seen.end()) && (it->second.frame == frame - 1);
        turned = paired && turning(it->second.pose, now);
        went_on = false;
        moved = false;
        jumped = STILL;
        spun = false;
        Seen next{ frame, now, { 0.0f, 0.0f, 0.0f }, { origin[0], origin[1], origin[2] }, 0, { 0.0f, 0.0f, 0.0f } };
        next.before_frame = (it != seen.end()) ? it->second.frame : (frame - 2);
        bool far = false;
        blinked = false;
        bool passed = false;
        if (it != seen.end()) {
            next.before_pose = it->second.pose;
            next.before_stepped = (it->second.before_frame == it->second.frame - 1);
            for (int c = 0; c < 3; c++) {
                next.before[c] = it->second.origin[c];
                next.before_step[c] = next.before_stepped ? (it->second.origin[c] - it->second.before[c]) : 0.0f;
            }
        }
        if (paired) {
            std::memcpy(next.stood, it->second.stood, sizeof(next.stood));
            float d = 0.0f;
            for (int c = 0; c < 3; c++) {
                d += (origin[c] - it->second.origin[c]) * (origin[c] - it->second.origin[c]);
            }
            moved = d >= (MOVING * MOVING);
            if (moved) {
                // Its step against its step of the frame before, the way RT64 weighs it (rt64_rigid_body.cpp): that
                // step's length and the cosine between the two (0 where it had none), at least a millionth.
                float step = std::sqrt(d);
                float before = 0.0f;
                float along = 0.0f;
                if (it->second.before_frame == frame - 2) {
                    for (int c = 0; c < 3; c++) {
                        float b = it->second.origin[c] - it->second.before[c];
                        before += b * b;
                        along += b * (origin[c] - it->second.origin[c]);
                    }
                    before = std::sqrt(before);
                }
                float cosine = std::fmax(along / (std::fmax(before, 1e-6f) * step), 1e-6f);
                float reach = std::sqrt(origin[0] * origin[0] + origin[1] * origin[1] + origin[2] * origin[2]);
                bool far_enough = step >= (HOPPING * reach);
                bool jump = ((step / cosine) >= (JUMPING * std::fmax(before, 1e-6f))) && far_enough;
                bool known = it->second.before_frame == frame - 2;
                bool leapt = jump && known && (step >= (JUMPING * before)) && (step >= (LEAPING * reach));
                bool took = jump && (step >= (TAKING * reach)) && took_place(id, origin, frame);
                // Set off: from a step under 5 units, against it, past where it eased to a stop and turned, having come
                // 5 units or more back from there (the header says why).
                if (it->second.eased && (it->second.before_frame == frame - 2) && (before < MOVING) && (along < 0.0f)) {
                    float past = 0.0f;
                    float back = 0.0f;
                    for (int c = 0; c < 3; c++) {
                        past += (origin[c] - it->second.eased_at[c]) * (origin[c] - it->second.origin[c]);
                        back += (it->second.origin[c] - it->second.eased_at[c]) *
                                (it->second.origin[c] - it->second.eased_at[c]);
                    }
                    next.set_off = (past > 0.0f) && (back >= (MOVING * MOVING));
                }
                // Leapt or jumped from a step it took in the frame before, set off or going on (the header says why).
                if (!jump) {
                    jumped = STILL;
                } else if (leapt || took) {
                    jumped = (step >= (FLINGING * reach)) ? FLUNG :
                             ((!took && (step < (SPRINGING * reach))) ? SPRANG : LEAPT);
                } else {
                    jumped = next.set_off ? STILL : (known ? STARTED : JUMPED);
                }
                next.hopped = !far_enough && !next.set_off &&
                              ((step / cosine) >= (JUMPING * std::fmax(before, 1e-6f)));
            }
            // Where it eased to a stop and turned back: its step and its step of the frame before under 5 units, the
            // one against the other. Kept while it steps under 5 units a frame.
            if (!moved) {
                next.eased = it->second.eased;
                std::memcpy(next.eased_at, it->second.eased_at, sizeof(next.eased_at));
                if (it->second.before_frame == frame - 2) {
                    float was = 0.0f;
                    float against = 0.0f;
                    for (int c = 0; c < 3; c++) {
                        float b = it->second.origin[c] - it->second.before[c];
                        was += b * b;
                        against += b * (origin[c] - it->second.origin[c]);
                    }
                    if ((was < (MOVING * MOVING)) && (against < 0.0f)) {
                        next.eased = true;
                        std::memcpy(next.eased_at, it->second.origin, sizeof(next.eased_at));
                    }
                }
            }
            blinked = (it->second.before_frame == frame - 2) &&
                      blink_back(it->second.before, it->second.origin, origin);
            if (moved && ((origin[2] < 0.0f) != (it->second.origin[2] < 0.0f))) {
                // Where its step came nearest the eye, against how far it came along the line of sight.
                float way[3];
                float long_way = 0.0f;
                float toward = 0.0f;
                for (int c = 0; c < 3; c++) {
                    way[c] = origin[c] - it->second.origin[c];
                    long_way += way[c] * way[c];
                    toward -= it->second.origin[c] * way[c];
                }
                float t = std::fmin(std::fmax(toward / long_way, 0.0f), 1.0f);
                float nearest = 0.0f;
                for (int c = 0; c < 3; c++) {
                    float at = it->second.origin[c] + (t * way[c]);
                    nearest += at * at;
                }
                float sight = way[2];
                passed = (nearest <= (PASSING * PASSING * sight * sight)) &&
                         !((jumped == STILL) && (views[camera_of(id)].moved <= (EYE_SHARE * std::sqrt(long_way))) &&
                           went_with(id, it->second, origin, frame));
            }
            float axis[3];
            float trace = turn_between(it->second.pose, now, axis);
            float length = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
            const float* spin = it->second.spin;
            bool going_on = (trace > FLIP_TRACE) && (length >= SPIN_AXIS) &&
                            ((axis[0] * spin[0] + axis[1] * spin[1] + axis[2] * spin[2]) >= (SPIN_SAME * length));
            bool turned_far = trace < TURN_TRACE;
            // A limb goes on with its turn where it does against its body too: its body's turn in the frame isn't its own
            // (the header says why).
            const Seen* body = body_of(id, frame);
            float limb_axis[3] = {};
            float limb_length = 0.0f;
            const Seen* late = (body == nullptr) ? body_to_come(id, frame) : nullptr;
            if (body != nullptr) {
                float limb_trace = turn_between(against(it->second.pose, body->before_pose), against(now, body->pose),
                                                limb_axis);
                limb_length = std::sqrt(limb_axis[0] * limb_axis[0] + limb_axis[1] * limb_axis[1] +
                                        limb_axis[2] * limb_axis[2]);
                const float* limb_spin = it->second.limb_spin;
                going_on = going_on ||
                           ((trace > FLIP_TRACE) && (limb_trace > FLIP_TRACE) && (limb_length >= SPIN_AXIS) &&
                            ((limb_axis[0] * limb_spin[0] + limb_axis[1] * limb_spin[1] +
                              limb_axis[2] * limb_spin[2]) >= (SPIN_SAME * limb_length)));
            }
            // Where it first stood, and how far from there it is now, or was in the frame before where its body is still
            // to come.
            float way[3];
            const float* stood = next.stood;
            if (((body != nullptr) || (late != nullptr)) &&
                ((stood[0] != 0.0f) || (stood[1] != 0.0f) || (stood[2] != 0.0f) ||
                 ((body != nullptr) ? way_from_body(it->second.origin, body->before, body->before_pose, next.stood) :
                                      way_from_body(it->second.origin, late->origin, late->pose, next.stood))) &&
                ((body != nullptr) ? way_from_body(origin, body->origin, body->pose, way) :
                                     way_from_body(it->second.origin, late->origin, late->pose, way))) {
                float off = 0.0f;
                for (int c = 0; c < 3; c++) {
                    off += (way[c] - stood[c]) * (way[c] - stood[c]);
                }
                auto model = models_seen.find(id >> MODEL_SHIFT);
                if ((off >= (JOINTED * JOINTED)) && (model != models_seen.end())) {
                    model->second.figure = true;
                }
            }
            // A figure's limb that starts or turns back a swing is drawn partway with its body (the header says why).
            const bool swung = ((body != nullptr) || (late != nullptr)) && (trace > FLIP_TRACE) && is_figure(id);
            far = turned_far && !going_on && !swung;
            went_on = turned_far && going_on;
            // A far turn on its way: it moved 5 units or more, to within a quarter of its step of where its step of
            // the frame before goes on to (the header says why).
            if (far && moved && (it->second.before_frame == frame - 2)) {
                float off = 0.0f;
                float step = 0.0f;
                for (int c = 0; c < 3; c++) {
                    float ahead = (2.0f * it->second.origin[c]) - it->second.before[c];
                    off += (origin[c] - ahead) * (origin[c] - ahead);
                    step += (origin[c] - it->second.origin[c]) * (origin[c] - it->second.origin[c]);
                }
                spun = std::isfinite(off) && (off <= (ALONG * ALONG * step));
            }
            next.turned_over = far && !spun && (it->second.pose.sign == now.sign);
            if (!far && (limb_length >= SPIN_AXIS) && (it->second.pose.sign == now.sign)) {
                for (int c = 0; c < 3; c++) {
                    next.limb_spin[c] = limb_axis[c] / limb_length;
                }
            }
            if (!far && (length >= SPIN_AXIS) && (it->second.pose.sign == now.sign)) {
                for (int c = 0; c < 3; c++) {
                    next.spin[c] = axis[c] / length;
                }
            }
        }
        bool same = (it == seen.end()) ||
                    ((it->second.pose.sign == now.sign) && (!far || spun) && !passed);
        seen[id] = next;
        // A part that collapses what it draws isn't interpolated (nothing is drawn), unless it is flat and was flat in
        // the frame before, or is new (the header says why).
        return same && ((now.sign != 0) || (now.flat && ((it == seen.end()) || it->second.pose.flat)));
    }
}

// mp_model_camera(camera, view, projection), a native a game's patch calls as it sets a camera up for a frame, with the
// camera's view and projection: whether the camera cut to another shot, so its models' parts aren't interpolated.
extern "C" void mp_model_camera(uint8_t* rdram, recomp_context* ctx) {
    int32_t camera = (int32_t)ctx->r4;
    if ((camera < 0) || (camera >= CAMERAS)) {
        return;
    }
    cut[camera] = camera_cut(rdram, ctx->r5, ctx->r6, views[camera]);
    read_world(rdram, ctx->r5, views[camera]);
    // A perspective's m11 is one over the lens, and m23 what sets w from z.
    const float m11 = element(rdram, ctx->r6, 5);
    const float m23 = element(rdram, ctx->r6, 11);
    lens[camera] = ((m11 != 0.0f) && std::isfinite(m23 / m11)) ? std::fabs(m23 / m11) : 0.0f;
    views[camera].setups++;
    drawing_camera = camera;
}

// mp_model_camera_backdrop(panned), a native a game's patch calls as it draws a picture behind the models of the camera
// it set up last, a picture that moves with that camera and tells a cut its own way: panned 1 where the picture moved
// on from the frame before's, 0 where it cut. Either's cut is both's, the two being one picture: the camera cuts where
// the picture does, and it returns whether the camera cut, for the picture to cut too. Mario Party 2's board map
// (lib/mario-party-engine's board_back.c), whose 3D spaces and characters stand on it.
extern "C" void mp_model_camera_backdrop(uint8_t* rdram, recomp_context* ctx) {
    int32_t panned = (int32_t)ctx->r4;
    int32_t camera = drawing_camera;
    if ((camera < 0) || (camera >= CAMERAS)) {
        _return(ctx, (int32_t)(panned == 0));
        return;
    }
    if ((panned == 0) && !cut[camera]) {
        cut[camera] = true;
        views[camera].step = 0.0f;
        views[camera].moved = INFINITY;
    }
    _return(ctx, (int32_t)cut[camera]);
}

// The field of view's height a camera's models are drawn with, in degrees, as the game keeps it (a float's word), from a
// game that doesn't call mp_model_camera.
extern "C" void mp_model_lens(int32_t camera, int32_t fovy) {
    float degrees;
    std::memcpy(&degrees, &fovy, sizeof(degrees));
    if ((camera >= 0) && (camera < CAMERAS)) {
        lens[camera] = ((degrees > 0.0f) && (degrees < 180.0f)) ? std::tan(degrees * 0.5f / 57.29578f) : 0.0f;
    }
}

extern "C" void mp_model_slot(uint8_t*, int32_t camera, int32_t slot, gpr data) {
    if ((slot < 0) || (slot >= SLOTS) || (camera < 0) || (camera >= CAMERAS)) {
        walking = -1;
        return;
    }
    if (slot_data[slot] != data) {
        Reloaded& r = reloaded[slot];
        r.pending = (slot_data[slot] != 0);
        r.generation = slot_generation[slot];
        r.parts_sum = slot_parts_sum[slot];
        r.parts = slot_parts[slot];
        slot_data[slot] = data;
        slot_generation[slot]++;
        r.new_generation = slot_generation[slot];
    }
    walking = slot;
    walking_data = data;
    walking_camera = (uint32_t)camera;
    walk_number++;
    walk_parts_sum[slot] = 0;
    walk_parts[slot] = 0;
}

// The model in the slot was put elsewhere, not moved there, since it was last drawn (the header says why).
extern "C" void mp_model_leapt(int32_t slot) {
    if ((slot >= 0) && (slot < SLOTS)) {
        leaps[slot]++;
    }
}

// recomp_model_leapt(slot), a native the patches call.
extern "C" void recomp_model_leapt(uint8_t*, recomp_context* ctx) {
    mp_model_leapt((int32_t)ctx->r4);
}

extern "C" void mp_model_slot_end(uint8_t*) {
    if (walking >= 0) {
        slot_parts_sum[walking] = walk_parts_sum[walking];
        slot_parts[walking] = walk_parts[walking];
    }
    walking = -1;
}

extern "C" void mp_model_course(uint8_t*, int32_t camera) {
    course_camera = ((camera >= 0) && (camera < CAMERAS)) ? camera : -1;
    course_now.count = 0;
    course_mtx = 0;
    course_left_count = 0;
    course_queuing_left = false;
    course_full = false;
}

extern "C" void mp_model_course_end(uint8_t*) {
    course_camera = -1;
    course_queuing_left = false;
}

// mp_model_course_cell(model, part, mtx, sort, sp), a native a game's hook calls as its course's draw queues a cell,
// with the cell's model and part, the matrix it is drawn at, the one its queue sorts it by and the draw's stack: the
// cell kept as the draw's own, but for one queued again (mp_model_course_left).
extern "C" void mp_model_course_cell(uint8_t*, gpr model, int32_t part, gpr mtx, gpr sort, gpr sp) {
    if ((course_camera < 0) || course_queuing_left) {
        return;
    }
    course_mtx = mtx;
    if (course_now.count < COURSE_CELLS) {
        course_now.cells[course_now.count++] = CourseCell{ model, part, (int32_t)(sort - sp) };
    } else {
        course_full = true; // its cells past these unknown, a cell of the frame before may still be drawn: none again
    }
}

// mp_model_course_left(index, frame, cell), a native a game's hook calls as its course's draw ends, with the frame's
// number, for index 0 up until it returns 0: the cell the same draw queued in the frame before and this one didn't, of
// a model it queued a cell of (so one still there), each as the game's queue takes it: its model, its part, this draw's
// matrix and, at cell[3], where the matrix it is sorted by lies from the draw's stack pointer (the draw's own, which
// it fills again each frame). The hook queues it again (the header says why): drawn as the cell it was, its ID that of
// the frame before, it moves with the course between the frames. Kept for one frame: a cell queued again isn't the
// draw's own.
extern "C" int32_t mp_model_course_left(uint8_t* rdram, int32_t index, int32_t frame, gpr* cell) {
    if (course_camera < 0) {
        return 0;
    }
    if ((index == 0) && !course_queuing_left) {
        course_queuing_left = true;
        course_left_count = 0;
        int32_t camera = course_camera;
        int32_t draw = (course_draw_frame[camera] == frame) ? (course_draw_index[camera] + 1) : 0;
        course_draw_frame[camera] = frame;
        course_draw_index[camera] = draw;
        if (draw >= COURSE_DRAWS) {
            return 0;
        }
        CourseDraw& before = course_draws[camera][draw];
        if ((before.frame == (frame - 1)) && (course_mtx != 0) && !course_full) {
            for (int32_t i = 0; i < before.count; i++) {
                const CourseCell& c = before.cells[i];
                bool now = false;
                bool model = false;
                for (int32_t k = 0; !now && (k < course_now.count); k++) {
                    const CourseCell& n = course_now.cells[k];
                    model = model || (n.model == c.model);
                    now = (n.model == c.model) && (n.part == c.part);
                }
                for (int32_t k = 0; !now && (k < course_left_count); k++) {
                    now = (course_left[k].model == c.model) && (course_left[k].part == c.part);
                }
                if (!now && model) {
                    course_left[course_left_count++] = c;
                }
            }
        }
        before.frame = frame;
        before.count = course_now.count;
        std::memcpy(before.cells, course_now.cells, sizeof(CourseCell) * (size_t)course_now.count);
    }
    if ((index < 0) || (index >= course_left_count)) {
        return 0;
    }
    const CourseCell& c = course_left[index];
    cell[0] = c.model;
    cell[1] = (gpr)c.part;
    cell[2] = course_mtx;
    cell[3] = (gpr)c.sort;
    return 1;
}

static void queued_matrix(int32_t place, gpr mtx, bool witness) {
    if ((place < 0) || (place >= QUEUE)) {
        return;
    }
    queueing_on();
    queued_at[place] = QueuedAt{ mtx, queueing, witness };
    queued_end = std::max(queued_end, place + 1);
}

// The matrix of the part just queued (mp_model_queued) at a place of the queue, where a game's hook knows it.
extern "C" void mp_model_queued_at(uint8_t*, int32_t place, gpr mtx) {
    queued_matrix(place, mtx, true);
}

// The same, for a game whose slots aren't told to have gone with their camera by it (went_with_queue): only a model's
// dealt part numbers are (dealt_on), and slots that look alike and traded places (queued_goes_on). Mario Party 3 says
// it so.
extern "C" void mp_model_queued_matrix(uint8_t*, int32_t place, gpr mtx) {
    queued_matrix(place, mtx, false);
}

extern "C" void mp_model_queued(uint8_t*, int32_t place, int32_t part, gpr model) {
    if ((place < 0) || (place >= QUEUE)) {
        return;
    }
    queueing_on();
    queued_model[place] = model;
    queued_rank[place] = NO_RANK;
    if ((walking < 0) && (course_camera >= 0) && (part >= 0) && (part < PARTS)) {
        auto it = course_models.find(model);
        if (it == course_models.end()) {
            if (course_models.size() >= COURSE_MODELS) {
                course_models.clear();
            }
            it = course_models.emplace(model, (uint32_t)course_models.size()).first;
        }
        queued[place] = COURSE_ID_BASE | ((uint32_t)course_camera << COURSE_CAMERA_SHIFT) | (it->second << 12) | (uint32_t)part;
        return;
    }
    // A loose part, or one of a model held at a part of the model walked (the header says why): its camera goes in as it
    // is pushed, as the camera last set up.
    if (((walking < 0) || (model != walking_data)) && (model != 0) && (part >= 0) && (part < PARTS)) {
        auto it = loose_models.find(model);
        if (it == loose_models.end()) {
            if (loose_models.size() >= LOOSE_MODELS) {
                loose_models.clear();
            }
            it = loose_models.emplace(model, (uint32_t)loose_models.size()).first;
        }
        queued[place] = LOOSE_ID_BASE | (it->second << MODEL_SHIFT) | (uint32_t)part;
        return;
    }
    if ((walking < 0) || (model != walking_data) || (part < 0) || (part >= PARTS)) {
        queued[place] = 0;
        return;
    }
    if (part_walk[part] != walk_number) {
        part_walk[part] = walk_number;
        part_copies[part] = 0;
    }
    if (part_copies[part] >= COPIES) {
        queued[place] = 0;
        return;
    }
    slot_queued[walking_camera][walking] = queueing;
    queued_rank[place] = part_copies[part];
    part_copies[part]++;
    walk_parts_sum[walking] += ((uint32_t)part + 1u) * 2654435761u;
    walk_parts[walking]++;
    // The copy's number goes in as it is pushed (mp_model_push), by where it is drawn.
    queued[place] = ID_BASE | (walking_camera << CAMERA_SHIFT) |
                    ((slot_generation[walking] & (GENERATIONS - 1)) << GENERATION_SHIFT) |
                    ((uint32_t)walking << MODEL_SHIFT) | (uint32_t)part;
    if (copies.size() > SLOTS * 64) {
        for (auto it = copies.begin(); it != copies.end();) {
            it = ((walk_number - it->second.walk) > (uint32_t)(SLOTS * 60)) ? copies.erase(it) : std::next(it);
        }
    }
    Copies& c = copies[queued[place]];
    if (c.walk != walk_number) {
        if (c.walked == 0) {
            c.frame = -2;
        }
        c.walk = walk_number;
        c.walked = 0;
    }
    c.walked++;
}

// Whether part a traded places with part b in the frame and leapt: each stands where the other stood in the frame
// before, and a moved a hundredth of its distance from the eye or more, not found to have leapt (other than sprung off)
// or been put back already. The header says why.
static bool traded(const Placed& a, const Placed& b) {
    return a.stepped && b.stepped && ((a.jumped < LEAPT) || (a.jumped == STARTED) || (a.jumped == SPRANG)) &&
           same_place(a.was, b.origin) && same_place(b.was, a.origin) && took_far(a.was, a.origin);
}

// A part's place in its group: put at its new place where it jumped further than its camera turned or moved (where
// its camera turned, where it was flung or put back; where it only moved, where it leapt; where it neither turned nor
// moved, where it jumped with no step of the frame before or leapt far or onto another's place: the header says why),
// interpolated otherwise, and SKIP where it is drawn at its own matrix.
static uint8_t position_of(bool keep, uint8_t turned, uint8_t jumped) {
    if (!keep) {
        return G_EX_COMPONENT_SKIP;
    }
    if (jumped == STARTED) {
        return G_EX_COMPONENT_INTERPOLATE;
    }
    if (jumped == SPRANG) {
        return (turned == CAMERA_MOVED) ? G_EX_COMPONENT_SKIP : G_EX_COMPONENT_INTERPOLATE;
    }
    return (jumped > turned) ? G_EX_COMPONENT_SKIP : G_EX_COMPONENT_INTERPOLATE;
}

// The group's two commands at the address: the part interpolated (its components AUTO, its place as given, its turn
// at its own where it turned far on its way, its scale and skew the new frame's where its place is, and its turn too
// where its camera turned: the header says why) or drawn at its own matrix.
static void group(uint8_t* rdram, gpr at, uint32_t id, bool keep, uint8_t position, bool spun = false,
                  uint8_t turned = STILL) {
    uint8_t component = keep ? G_EX_COMPONENT_AUTO : G_EX_COMPONENT_SKIP;
    uint8_t size = (keep && (position != G_EX_COMPONENT_SKIP)) ? G_EX_COMPONENT_AUTO : G_EX_COMPONENT_SKIP;
    const bool new_turn = spun || ((position == G_EX_COMPONENT_SKIP) && (turned == CAMERA_TURNED));
    uint8_t rotation = (keep && !new_turn) ? G_EX_COMPONENT_AUTO : G_EX_COMPONENT_SKIP;
    const bool scrolled_part = keep && (scroll_of(id) != nullptr);
    uint8_t texcoords = scrolled_part ? G_EX_COMPONENT_INTERPOLATE : G_EX_COMPONENT_SKIP;
    uint8_t vertices = scrolled_part ? G_EX_COMPONENT_AUTO : G_EX_COMPONENT_SKIP;
    GfxCommand commands[2];
    gEXMatrixGroup(&commands[0], id, G_EX_INTERPOLATE_DECOMPOSE, G_EX_PUSH, MODELVIEW, position, rotation,
                   size, size, component, vertices, G_EX_COMPONENT_AUTO, G_EX_ORDER_LINEAR,
                   G_EX_EDIT_NONE, G_EX_ASPECT_AUTO, texcoords, G_EX_COMPONENT_AUTO);
    for (int i = 0; i < 2; i++) {
        MEM_W(i * 8, at) = commands[i].values.word0;
        MEM_W(i * 8 + 4, at) = commands[i].values.word1;
    }
}

// The second word of a group's parameters (gEXMatrixGroup's) with only its perspective and vertices set, for their bits.
static uint32_t group_parameters(uint8_t perspective, uint8_t vertices) {
    GfxCommand commands[2];
    gEXMatrixGroup(&commands[0], 0, G_EX_INTERPOLATE_SIMPLE, G_EX_NOPUSH, 0, G_EX_COMPONENT_SKIP, G_EX_COMPONENT_SKIP,
                   G_EX_COMPONENT_SKIP, G_EX_COMPONENT_SKIP, perspective, vertices, G_EX_COMPONENT_SKIP, 0, G_EX_EDIT_NONE,
                   0, G_EX_COMPONENT_SKIP, G_EX_COMPONENT_SKIP);
    return commands[1].values.word0;
}

// A sparkle's group (split_sparkles) at `at`: its part's group at `part` with the sparkle's ID, and its vertices
// interpolated where its part is (its perspective not SKIP) and the sparkle didn't jump.
static void sparkle_group(uint8_t* rdram, gpr part, gpr at, uint32_t id, bool jumped) {
    static const uint32_t perspective_bits = group_parameters(3, G_EX_COMPONENT_SKIP);
    static const uint32_t vertex_bits = group_parameters(G_EX_COMPONENT_SKIP, 3);
    static const uint32_t vertices_auto = group_parameters(G_EX_COMPONENT_SKIP, G_EX_COMPONENT_AUTO);
    uint32_t parameters = (uint32_t)MEM_W(8, part);
    const bool keep = (parameters & perspective_bits) != 0;
    parameters = (parameters & ~vertex_bits) | ((keep && !jumped) ? vertices_auto : 0);
    MEM_W(0, at) = MEM_W(0, part);
    MEM_W(4, at) = (int32_t)id;
    MEM_W(8, at) = (int32_t)parameters;
    MEM_W(12, at) = MEM_W(12, part);
}

// A part's group (above) written again, and those of its draws again and its sparkles with it.
// A part in its stand-in's group (put back, the header says how) is drawn partway from the stand-in however its camera
// turned or moved, and its draws again at their new place.
static void regroup(uint8_t* rdram, Placed& p, bool keep, uint8_t turned) {
    uint8_t position = position_of(keep, turned, p.jumped);
    if (p.wrap_id != 0) {
        group(rdram, p.group, p.wrap_id, keep, position_of(keep, STILL, STILL));
    }
    else {
        group(rdram, p.group, p.id, keep, position, p.spun, turned);
    }
    for (int i = 0; i < p.agains; i++) {
        group(rdram, p.again[i], p.id | AGAIN_ID, keep, (p.wrap_id != 0) ? G_EX_COMPONENT_SKIP : position,
              (p.wrap_id == 0) && p.spun, (p.wrap_id == 0) ? turned : STILL);
    }
    for (uint16_t i = 0; i < p.sparkles; i++) {
        const SparkleGroup& sparkle = sparkle_groups[p.sparkle_first + i];
        sparkle_group(rdram, p.group, sparkle.at, sparkle.id, sparkle.jumped);
    }
}

// An untagged part of a known camera: drawn at its own matrix in a group of no ID where its camera cut, and otherwise
// in its camera's and model's group, paired by RT64 among that group's draws alone (the header says why), as the tag's
// gEXEnable and group, which mp_model_pop pops. Nothing where its camera isn't known, or neither cut nor model is.
static gpr untagged(uint8_t* rdram, gpr at, int32_t camera, gpr model) {
    if ((camera < 0) || (camera >= CAMERAS) || (!cut[camera] && (model == 0))) {
        return at;
    }
    GfxCommand commands[3];
    gEXEnable(&commands[0]);
    if (cut[camera]) {
        gEXMatrixGroupNoInterpolate(&commands[1], G_EX_PUSH, MODELVIEW, G_EX_EDIT_NONE);
    }
    else {
        uint32_t id = UNTAGGED_ID_BASE | ((uint32_t)camera << UNTAGGED_CAMERA_SHIFT) | ((uint32_t)model & UNTAGGED_MODELS);
        gEXMatrixGroup(&commands[1], id, G_EX_INTERPOLATE_DECOMPOSE, G_EX_PUSH, MODELVIEW, G_EX_COMPONENT_AUTO,
                       G_EX_COMPONENT_AUTO, G_EX_COMPONENT_AUTO, G_EX_COMPONENT_AUTO, G_EX_COMPONENT_AUTO,
                       G_EX_COMPONENT_SKIP, G_EX_COMPONENT_AUTO, G_EX_ORDER_AUTO, G_EX_EDIT_NONE, G_EX_ASPECT_AUTO,
                       G_EX_COMPONENT_SKIP, G_EX_COMPONENT_AUTO);
    }
    for (int i = 0; i < 3; i++) {
        MEM_W(i * 8, at) = commands[i].values.word0;
        MEM_W(i * 8 + 4, at) = commands[i].values.word1;
    }
    pushed = true;
    return at + 24;
}

// The IDs of the parts drawn through another's load since the last part drawn through its own, each loaded in its
// group as the part's own gSPMatrix and one vertex, which RT64 makes a transform of the ID, drawing nothing (the header
// says why). Dropped where the list hasn't room for them, or in another frame.
static gpr load_unloaded(uint8_t* rdram, gpr at, int32_t frame, gpr list, int32_t list_bytes) {
    int32_t count = unloaded_count;
    unloaded_count = 0;
    if ((count == 0) || (frame != unloaded_frame) || (frame != placed_frame) ||
        (((int32_t)(list + list_bytes - at) - TAG_BYTES - 8 - count * LOAD_BYTES) < (list_bytes / 4))) {
        return at;
    }
    GfxCommand enable;
    gEXEnable(&enable);
    MEM_W(0, at) = enable.values.word0;
    MEM_W(4, at) = enable.values.word1;
    at += 8;
    for (int32_t i = 0; i < count; i++) {
        const Unloaded& u = unloaded[i];
        if (placed_count < PLACED) {
            Placed& p = placed[placed_count++];
            p = Placed{};
            p.id = u.id;
            p.group = at;
            p.keep = u.keep;
            p.jumped = u.jumped;
            p.course = true;
            p.wrapped = -1;
        }
        group(rdram, at, u.id, u.keep, position_of(u.keep, turning_camera[u.camera], u.jumped), false,
              turning_camera[u.camera]);
        at += 16;
        GfxCommand pop;
        gEXPopMatrixGroup(&pop, MODELVIEW);
        uint32_t words[6] = { u.word0, u.word1, ONE_VERTEX, u.word1, pop.values.word0, pop.values.word1 };
        for (int w = 0; w < 6; w++) {
            MEM_W(w * 4, at) = words[w];
        }
        at += 24;
    }
    return at;
}

// A part put back along its way (the header says how): where the game put it back by about the move it was put back
// by the time before, and its stand-in was drawn in the frame before, the part's own ID loaded at its matrix, drawing
// nothing, and the part to be drawn in its stand-in's group (here.wrap_id); otherwise its stand-in, where it was put
// back before, drawn at its matrix moved on by that move: its group, the matrix's floats in the list (branched past),
// gEXMatrixFloat and one vertex, which RT64 makes a transform of the stand-in's ID, drawing nothing. `steady` where it
// was drawn in the three frames before, stepping evenly, `was_step` its step of the frame before then. Nothing where
// the list hasn't room. And never from the stand-in where the part was put back as another part of its model's copy
// jumped another way (the header says why).
static gpr wrap_tag(uint8_t* rdram, gpr at, Placed& here, gpr mtx, bool kept, bool steady, const float was_step[3],
                    int32_t frame, gpr list, int32_t list_bytes) {
    here.wrap_id = 0;
    float step[3] = {};
    float back[3] = {};
    float along = 0.0f;
    float length = 0.0f;
    float was_length = 0.0f;
    for (int c = 0; steady && (c < 3); c++) {
        step[c] = here.origin[c] - here.was[c];
        back[c] = step[c] - was_step[c];
        along += step[c] * was_step[c];
        length += step[c] * step[c];
        was_length += was_step[c] * was_step[c];
    }
    // Put back: it moved 5 units or more, against its step of the frame before and more than twice as far, and not with
    // another model's part that wasn't (the header says why).
    const bool put_back = steady && (length >= (MOVING * MOVING)) && (along < 0.0f) && (length > (4.0f * was_length)) &&
                          !went_with_drawn(here);
    // And a part put back before it in this frame that went with this one wasn't: it was only drawn first. It is placed
    // as it was before, and its stand-in, made of that move, isn't kept past this frame.
    for (size_t i = 0; !put_back && (i < placed_count); i++) {
        Placed& other = placed[i];
        if (other.course || !other.stepped || (other.jumped != PUT_BACK) || !went_with_part(here, other)) {
            continue;
        }
        if ((other.wrapped >= 0) && (wraps[other.wrapped].id == other.id)) {
            wraps[other.wrapped].wrapped = frame - WRAP_KEPT;
        }
        other.wrapped = -1;
        other.jumped = other.jumped_before;
        const uint32_t other_camera = camera_of(other.id);
        regroup(rdram, other, drawn_kept(other, other_camera), turning_camera[other_camera]);
    }
    // Put back as its model's copy jumped another way: another part of it drawn before it in this frame jumped off its
    // step by 5 units or more, more than 60 degrees off this part's jump. And a part of the copy put back before it in
    // this frame is marked so where this part jumped 5 units or more, more than 60 degrees off its jump (the header
    // says why).
    here.wrapped = -1;
    bool with_model = false;
    for (size_t i = 0; here.jumps && (i < placed_count); i++) {
        Placed& other = placed[i];
        if (other.course || !other.jumps || ((other.id >> COPY_SHIFT) != (here.id >> COPY_SHIFT))) {
            continue;
        }
        float facing = 0.0f;
        float other_length = 0.0f;
        float here_length = 0.0f;
        for (int c = 0; c < 3; c++) {
            facing += here.jump[c] * other.jump[c];
            other_length += other.jump[c] * other.jump[c];
            here_length += here.jump[c] * here.jump[c];
        }
        if (facing >= (WRAP_ALONG * std::sqrt(other_length * here_length))) {
            continue;
        }
        if (put_back && (other_length >= (MOVING * MOVING))) {
            with_model = true;
        }
        if ((other.wrapped >= 0) && (wraps[other.wrapped].id == other.id) && (here_length >= (MOVING * MOVING))) {
            wraps[other.wrapped].with_model = true;
            if (other.jumped == PUT_BACK) {
                other.jumped = other.jumped_before;
                const uint32_t other_camera = camera_of(other.id);
                regroup(rdram, other, drawn_kept(other, other_camera), turning_camera[other_camera]);
            }
        }
    }
    int32_t index = -1;
    int32_t free = -1;
    int32_t gone = -1;
    for (int32_t i = 0; i < WRAPS; i++) {
        const bool kept_now = (wraps[i].id != 0) && ((frame - wraps[i].wrapped) <= WRAP_KEPT) && (wraps[i].wrapped <= frame);
        if (kept_now && (wraps[i].id == here.id)) {
            index = i;
        }
        else if (!kept_now && (free < 0)) {
            free = i;
        }
        else if (kept_now && (wraps[i].seen < frame - 1) && ((gone < 0) || (wraps[i].seen < wraps[gone].seen))) {
            gone = i;
        }
    }
    // Where none is free, the one whose part went undrawn longest, not drawn in the frame before (the header says why).
    if (free < 0) {
        free = gone;
    }
    if (index >= 0) {
        wraps[index].seen = frame;
    }
    const bool room = ((int32_t)(list + list_bytes - at) - TAG_BYTES - STAND_IN_BYTES) >= (list_bytes / 4);
    if (put_back && (index >= 0)) {
        Wrap& w = wraps[index];
        float off = 0.0f;
        float size = 0.0f;
        for (int c = 0; c < 3; c++) {
            off += (back[c] - w.back[c]) * (back[c] - w.back[c]);
            size += w.back[c] * w.back[c];
        }
        const bool same = off <= (WRAP_SAME * WRAP_SAME * size);
        const bool stood = (w.stood == frame - 1);
        std::memcpy(w.back, back, sizeof(back));
        w.wrapped = frame;
        w.with_model = w.with_model || with_model;
        here.wrapped = index;
        // Put back by about the move of the time before is a loop, not a blink (a part put away doesn't come back by the
        // same move again and again), though it moved a tenth of its distance from the eye and its distance changed.
        if (same && stood && (kept || (here.doubt && !here.own)) && room && !w.with_model) {
            here.doubt = false;
            GfxCommand enable;
            gEXEnable(&enable);
            MEM_W(0, at) = enable.values.word0;
            MEM_W(4, at) = enable.values.word1;
            at += 8;
            group(rdram, at, here.id, false, G_EX_COMPONENT_SKIP);
            at += 16;
            GfxCommand pop;
            gEXPopMatrixGroup(&pop, MODELVIEW);
            uint32_t words[6] = { (G_MTX_COMMAND << 24) | (((64 - 1) / 8) << 19) | MTX_MODELVIEW_LOAD, (uint32_t)mtx,
                                  ONE_VERTEX, (uint32_t)mtx, pop.values.word0, pop.values.word1 };
            for (int i = 0; i < 6; i++) {
                MEM_W(i * 4, at) = words[i];
            }
            at += 24;
            here.wrap_id = WRAP_ID_BASE | (uint32_t)index;
            return at;
        }
    }
    else if (put_back) {
        if (free < 0) {
            return at;
        }
        index = free;
        wraps[index] = Wrap{ here.id, { back[0], back[1], back[2] }, frame, frame - 2, frame, with_model };
        here.wrapped = index;
    }
    // Put back and not drawn from its stand-in: put at its new place however its camera turned or moved, unless its
    // model's copy swung (the header says why).
    if (put_back && kept && ((here.jumped != STILL) || here.hopped) && !with_model && !wraps[index].with_model) {
        here.jumped = PUT_BACK;
    }
    if ((index < 0) || !room) {
        return at;
    }
    Wrap& w = wraps[index];
    float elements[16];
    for (int i = 0; i < 16; i++) {
        elements[i] = element(rdram, mtx, i);
    }
    for (int c = 0; c < 3; c++) {
        elements[12 + c] += w.back[c];
    }
    GfxCommand commands[STAND_IN_BYTES / 8];
    gEXEnable(&commands[0]);
    uint32_t floats = (uint32_t)at + 4 * 8;
    commands[3].values.word0 = G_DL_BRANCH;
    commands[3].values.word1 = floats + 8 * 8;
    for (int i = 0; i < 8; i++) {
        std::memcpy(&commands[4 + i].values.word0, &elements[i * 2], 4);
        std::memcpy(&commands[4 + i].values.word1, &elements[i * 2 + 1], 4);
    }
    gEXMatrixFloat(&commands[12], floats, MTX_MODELVIEW_LOAD);
    commands[14].values.word0 = ONE_VERTEX;
    commands[14].values.word1 = floats;
    gEXPopMatrixGroup(&commands[15], MODELVIEW);
    for (int i = 0; i < STAND_IN_BYTES / 8; i++) {
        if ((i == 1) || (i == 2)) {
            continue;
        }
        MEM_W(i * 8, at) = commands[i].values.word0;
        MEM_W(i * 8 + 4, at) = commands[i].values.word1;
    }
    group(rdram, at + 8, WRAP_ID_BASE | (uint32_t)index, false, G_EX_COMPONENT_SKIP);
    w.stood = frame;
    return at + STAND_IN_BYTES;
}

// The game scrolled a model's texture (Mario Party 1's func_80027C1C, Mario Party 3's func_8001E65C_main, its vertices'
// texture coordinates moved on by an offset wrapped at the texture's width and height): its slot and the texture's
// size, in texels.
extern "C" void mp_model_scrolled(uint8_t* rdram, int32_t slot, int32_t width, int32_t height) {
    (void)rdram;
    if ((slot < 0) || (slot >= SLOTS) || (width <= 0) || (height <= 0)) {
        return;
    }
    if (!std::count(scrolled, scrolled + scrolled_count, slot)) {
        scrolled[scrolled_count++] = slot;
    }
    scrolls[slot] = { width, height, push_frame };
}

extern "C" gpr mp_model_push(uint8_t* rdram, gpr at, int32_t place, gpr mtx, int32_t frame, gpr list,
                              int32_t list_bytes) {
    pushed = false;
    part_placed = -1;
    push_frame = frame;
    queueing_drawn = true;
    part_start = at;
    part_list = list;
    part_list_bytes = list_bytes;
    through_matrix = 0;
    bool loaded_before = course_load.valid;
    course_load.valid = false;
    if ((place < 0) || (place >= QUEUE)) {
        return at;
    }
    if (((int32_t)(list + list_bytes - at) - TAG_BYTES) < (list_bytes / 4)) {
        return at;
    }
    if (!is_course(queued[place])) {
        at = load_unloaded(rdram, at, frame, list, list_bytes);
    }
    if (queued[place] == 0) {
        return untagged(rdram, at, drawing_camera, queued_model[place]);
    }
    if (is_loose(queued[place])) {
        // The camera last set up, or where a game's patch sets none up (Mario Party 1), the camera whose models were
        // walked last: the game walks a camera's models and then draws its queue (the header says why).
        int32_t camera = (drawing_camera >= 0) ? drawing_camera : (int32_t)walking_camera;
        if ((camera < 0) || (camera >= CAMERAS)) {
            return at;
        }
        queued[place] = (queued[place] & ~((uint32_t)(CAMERAS - 1) << LOOSE_CAMERA_SHIFT)) |
                        ((uint32_t)camera << LOOSE_CAMERA_SHIFT);
    }
    // A course's part takes the number of the matrix it is drawn through (the header says why).
    if (frame != course_frame) {
        for (int c = 0; c < CAMERAS; c++) {
            course_before_count[c] = (frame == (course_frame + 1)) ? course_matrix_count[c] : 0;
            std::memcpy(course_before[c], course_matrices[c], sizeof(course_matrices[c]));
            course_matrix_count[c] = 0;
        }
        course_frame = frame;
    }
    uint32_t id = queued[place];
    if (is_course(id)) {
        uint32_t camera = camera_of(id);
        uint32_t words[16];
        for (int i = 0; i < 16; i++) {
            words[i] = MEM_W(i * 4, mtx);
        }
        int32_t m = 0;
        for (; m < course_matrix_count[camera]; m++) {
            if (std::memcmp(course_matrices[camera][m].words, words, sizeof(words)) == 0) {
                break;
            }
        }
        if ((m == course_matrix_count[camera]) && (m < COURSE_MATRICES)) {
            CourseMatrix& added = course_matrices[camera][m];
            std::memcpy(added.words, words, sizeof(words));
            for (int i = 0; i < 16; i++) {
                added.elements[i] = element(rdram, mtx, i);
            }
            // Numbered as the nearest matrix of the frame before not taken yet, or with a number neither frame took.
            auto taken = [&](uint32_t number) {
                for (int32_t k = 0; k < m; k++) {
                    if (course_matrices[camera][k].number == number) {
                        return true;
                    }
                }
                return false;
            };
            int32_t nearest = -1;
            float nearest_distance = 0.0f;
            for (int32_t k = 0; k < course_before_count[camera]; k++) {
                const CourseMatrix& before = course_before[camera][k];
                if (taken(before.number)) {
                    continue;
                }
                float distance = 0.0f;
                for (int i = 0; i < 16; i++) {
                    distance += (before.elements[i] - added.elements[i]) * (before.elements[i] - added.elements[i]);
                }
                if (std::isfinite(distance) && ((nearest < 0) || (distance < nearest_distance))) {
                    nearest = k;
                    nearest_distance = distance;
                }
            }
            if (nearest >= 0) {
                added.number = course_before[camera][nearest].number;
            }
            else {
                uint32_t number = 0;
                for (bool used = true; used; number += used ? 1 : 0) {
                    used = taken(number);
                    for (int32_t k = 0; !used && (k < course_before_count[camera]); k++) {
                        used = (course_before[camera][k].number == number);
                    }
                }
                added.number = number;
            }
            course_matrix_count[camera]++;
        }
        uint32_t number = (m < course_matrix_count[camera]) ? course_matrices[camera][m].number : COURSE_PAST;
        id |= number << COURSE_NUMBER_SHIFT;
        // A part new to the frame, or one whose ID was already drawn in it, right after a course part of its camera
        // drawn through the same matrix is drawn through that part's load (the header says why).
        auto last = seen.find(id);
        bool again = (last != seen.end()) && (last->second.frame == frame);
        bool before = (last != seen.end()) && (last->second.frame == frame - 1);
        if (loaded_before && (course_load.frame == frame) && (course_load.camera == camera) &&
            (course_load.end == at) && (std::memcmp(course_load.words, words, sizeof(words)) == 0) &&
            (again || !before)) {
            through_matrix = at;
            through_id = 0;
            if (!again) {
                Pose now = pose(rdram, mtx);
                float origin[3];
                for (int c = 0; c < 3; c++) {
                    origin[c] = element(rdram, mtx, 12 + c);
                }
                bool paired = false;
                bool turned = false;
                bool went_on = false;
                bool moved = false;
                bool spun = false;
                bool blinked = false;
                through_id = id;
                through_keep =
                    interpolated(id, now, origin, frame, paired, turned, went_on, moved, through_jumped, spun, blinked) &&
                    !blinked && !cut[camera];
                through_camera = camera;
            }
            course_load.valid = true;
            return at;
        }
        at = load_unloaded(rdram, at, frame, list, list_bytes);
        if (again) {
            // No group of its camera and model: Bobsled Run draws both views with one camera, each through its own
            // matrix, so that group would pair a part across the views.
            return untagged(rdram, at, (int32_t)camera, 0);
        }
        course_load = CourseLoad{ true, frame, camera, {}, 0 };
        std::memcpy(course_load.words, words, sizeof(words));
    }
    Pose now = pose(rdram, mtx);
    float origin[3];
    for (int c = 0; c < 3; c++) {
        origin[c] = element(rdram, mtx, 12 + c);
    }
    bool seemed_blink = false;
    if (!is_course(id)) {
        if (!is_loose(id)) {
            id = reloaded_id(id, now, origin, frame);
            id = followed_id(rdram, id, place, origin, frame);
        }
        float world_at[3];
        bool world = world_place(camera_of(id), origin, frame, world_at);
        int32_t copy = copy_number(id, origin, world, world_at,
                                    is_loose(id) ? NO_RANK : queued_rank[place], frame);
        seemed_blink = copy_blinked;
        if (is_loose(id)) {
            // Kept as long as a walked part's copies, which have their walk's number.
            copies[id].walk = walk_number;
        }
        if (copy < 0) {
            return untagged(rdram, at, (int32_t)camera_of(id), queued_model[place]);
        }
        id |= (uint32_t)copy << COPY_SHIFT;
        if (!is_loose(id)) {
            bool near_on = false;
            id = went_on_id(rdram, id, place, origin, frame, near_on);
            // One less than a blink off the way its ID was drawn the frame before didn't blink: its copy's number was told
            // against where the game drew its part number, which another part of its model may have gone on as (a rope's
            // last node setting off as the game deals its part numbers on along the rope).
            seemed_blink = seemed_blink && !near_on;
        }
    }
    uint32_t camera = camera_of(id);
    Placed here;
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) {
            here.rows[r * 3 + c] = element(rdram, mtx, r * 4 + c);
        }
    }
    auto last_seen = seen.find(id);
    here.stepped = (last_seen != seen.end()) && (last_seen->second.frame == frame - 1);
    const bool turned_over_before = here.stepped && last_seen->second.turned_over;
    // Whether it comes back from 0: its matrix collapsed what it drew in the frame before and doesn't now.
    const bool came_back = here.stepped && (last_seen->second.pose.sign == 0) && (now.sign != 0);
    if (here.stepped) {
        std::memcpy(here.was, last_seen->second.origin, sizeof(here.was));
        std::memcpy(here.was_rows, last_seen->second.rows, sizeof(here.was_rows));
    }
    // Its step of the frame before, where it was drawn in the three frames before and that step was about as long as
    // its step before it (within a quarter), for a part put back (wrap_tag; the header says why).
    bool steady = here.stepped && (last_seen->second.before_frame == frame - 2) && last_seen->second.before_stepped;
    here.jumps = here.stepped && (last_seen->second.before_frame == frame - 2);
    for (int c = 0; c < 3; c++) {
        here.jump[c] = here.jumps ? ((origin[c] - last_seen->second.origin[c]) -
                                     (last_seen->second.origin[c] - last_seen->second.before[c])) : 0.0f;
    }
    float was_step[3] = {};
    float was_length = 0.0f;
    float step_before = 0.0f;
    for (int c = 0; steady && (c < 3); c++) {
        was_step[c] = last_seen->second.origin[c] - last_seen->second.before[c];
        was_length += was_step[c] * was_step[c];
        step_before += last_seen->second.before_step[c] * last_seen->second.before_step[c];
    }
    if (steady) {
        was_length = std::sqrt(was_length);
        step_before = std::sqrt(step_before);
        steady = std::fabs(was_length - step_before) <= (WRAP_SAME * step_before);
    }
    bool paired = false;
    bool turned = false;
    bool went_on = false;
    bool moved = false;
    uint8_t jumped = STILL;
    bool spun = false;
    bool blinked = false;
    bool keep = interpolated(id, now, origin, frame, paired, turned, went_on, moved, jumped, spun, blinked) &&
                !cut[camera] && !(blinked && is_course(id));
    std::memcpy(seen[id].rows, here.rows, sizeof(here.rows));
    // A part that set off from where it eased to a stop isn't put back (the header says why).
    steady = steady && !seen[id].set_off;
    // Whether it flew: moved a fortieth of its distance from the eye or more since the frame before.
    bool flew = false;
    if (paired) {
        const Seen& was = seen[id];
        float d = 0.0f;
        float reach = 0.0f;
        for (int c = 0; c < 3; c++) {
            d += (origin[c] - was.before[c]) * (origin[c] - was.before[c]);
            reach += origin[c] * origin[c];
        }
        flew = std::sqrt(d) >= (FLYING * std::sqrt(reach));
    }

    // A part drawn at its own matrix draws the parts at its place at theirs too (the header says why). A part that
    // collapses draws nothing, so it holds nobody back: Mario Party 3's dial keeps one part at 0 every frame.
    if (frame != placed_frame) {
        placed_count = 0;
        placed_frame = frame;
        sparkle_group_count = 0;
        for (int c = 0; c < CAMERAS; c++) {
            paired_parts[c] = 0;
            turned_parts[c] = 0;
            moved_parts[c] = 0;
            flown_parts[c] = 0;
            turning_camera[c] = STILL;
        }
    }
    here.id = id;
    for (int c = 0; c < 3; c++) {
        here.origin[c] = origin[c];
    }
    here.agains = 0;
    here.sparkle_first = 0;
    here.sparkles = 0;
    here.doubt = false;
    here.back = false;
    here.carried = false;
    here.jumped = jumped;
    here.jumped_before = jumped;
    here.hopped = seen[id].hopped;
    here.wrap_id = 0;
    here.wrapped = -1;
    here.own = (now.sign != 0) && (!keep || !paired);
    // A part new to a model drawn in the frame before, or come back from 0, draws only itself at its own matrix (the
    // header says why).
    const bool model_before = model_drawn_before(id, frame);
    here.spreads = here.own && !(keep && !paired && model_before) && !came_back;
    here.fresh = here.own && keep && !paired && !model_before;
    // A figure's body turned too far holds all of the figure, and so does a limb that didn't in the frame before too
    // (the header says why).
    const bool body = ((id >> COPY_SHIFT) << COPY_SHIFT) == id;
    const bool far_limb = body && paired && !is_course(id) && !is_figure(id) && far_limb_drawn(id, origin, now, frame);
    here.whole = here.own && paired && seen[id].turned_over && (body || !turned_over_before) && is_figure(id);
    // A body drawn after a limb that turned too far, its model known for a figure only now, holds all of it (the header
    // says why).
    if (far_limb && !here.own) {
        here.own = true;
        here.spreads = true;
        here.whole = true;
        keep = false;
    }
    here.went_on = went_on && keep;
    here.spun = spun && keep;
    const float* spin = seen[id].spin;
    here.turns = spun || (spin[0] != 0.0f) || (spin[1] != 0.0f) || (spin[2] != 0.0f);
    // A course's part is never one thing with another part at its place (the header says why).
    here.course = is_course(id);
    size_t others = here.course ? 0 : placed_count;
    // A part whose move is that of a part of its model's copy drawn before it, as where the model only grew or shrank
    // about that part, jumped as that part did (the header says why).
    for (size_t i = 0; keep && paired && here.stepped && (i < others); i++) {
        const Placed& by = placed[i];
        if (!by.course && by.keep && !by.back && by.stepped && ((by.id >> COPY_SHIFT) == (id >> COPY_SHIFT)) &&
            ((by.jumped != here.jumped) || (by.hopped != here.hopped)) && carried(by, here)) {
            here.jumped = by.jumped;
            here.jumped_before = by.jumped_before;
            here.hopped = by.hopped;
            break;
        }
    }
    // A part of its camera drawn before it that traded places with it leapt, and so did this one, each that moved a
    // hundredth of its distance from the eye or more (the header says why).
    for (size_t i = 0; i < others; i++) {
        Placed& other = placed[i];
        if (other.course || (camera_of(other.id) != camera)) {
            continue;
        }
        if (other.keep && traded(other, here)) {
            other.jumped = LEAPT;
            regroup(rdram, other, drawn_kept(other, camera), turning_camera[camera]);
        }
        if (keep && paired && traded(here, other)) {
            here.jumped = LEAPT;
        }
    }
    const float held_place = held_share(camera);
    // A part turned more than 75 degrees, going on with its turn, at the place of another model's part that turned 10
    // degrees or more too, is drawn at its own matrix after all (the header says why), and so are the parts at its
    // place, below. A figure's part and what it holds go on together.
    for (size_t i = 0; i < others; i++) {
        Placed& other = placed[i];
        if (other.course || (camera_of(other.id) != camera) || ((other.id >> MODEL_SHIFT) == (id >> MODEL_SHIFT)) ||
            !same_place(other.origin, here.origin, held_place) || is_figure(id) || is_figure(other.id)) {
            continue;
        }
        if (here.went_on && other.turns && !here.own && turned_against(other.id, id, frame)) {
            here.own = true;
            here.spreads = true;
            keep = false;
        }
        if (other.went_on && here.turns && !other.own && turned_against(id, other.id, frame)) {
            other.own = true;
            other.spreads = true;
            other.keep = false;
            regroup(rdram, other, false, STILL);
        }
    }
    for (size_t i = 0; i < others; i++) {
        Placed& other = placed[i];
        if (other.course || (camera_of(other.id) != camera) || (other.own == here.own)) {
            continue;
        }
        const Placed& by = here.own ? here : other;
        const bool one_figure = by.whole && ((other.id >> COPY_SHIFT) == (id >> COPY_SHIFT));
        if (!by.spreads || (!one_figure && !same_place(other.origin, here.origin, by.fresh ? std::fmin(NEW_PLACE, held_place) : held_place))) {
            continue;
        }
        if (here.own) {
            other.own = true;
            other.spreads = true;
            other.keep = false;
            regroup(rdram, other, false, STILL);
        }
        else {
            here.own = true;
            here.spreads = true;
            keep = false;
        }
    }

    // A part that leapt as one with another model's part drawn partway is drawn partway too, whichever of the two is
    // drawn first (the header says why).
    for (size_t i = 0; keep && paired && !blinked && (i < others); i++) {
        Placed& other = placed[i];
        if (!other.keep || other.back) {
            continue;
        }
        if (leapt_with(other, here)) {
            here.jumped = STARTED;
            here.jumped_before = STARTED;
        }
        else if (leapt_with(here, other)) {
            other.jumped = STARTED;
            other.jumped_before = STARTED;
            regroup(rdram, other, drawn_kept(other, camera), turning_camera[camera]);
        }
    }

    // Whether the camera turned or moved, and whether it flew, by most of its parts (the header says why), its parts
    // tagged before this one rewritten where that changed.
    here.doubt = seemed_blink && keep && paired;
    here.back = blinked && keep && paired;
    here.spreads = here.spreads || (here.back && (now.sign != 0) && !came_back);
    // A part at the place of one that seemed to blink back is drawn as it is, whichever of the two is drawn first, as
    // those at the place of a part drawn at its own matrix are: a player who blinks isn't drawn in two places.
    for (size_t i = 0; keep && paired && (i < others); i++) {
        Placed& other = placed[i];
        if (!other.keep || (camera_of(other.id) != camera) || (other.back == here.back) ||
            !(here.back ? here : other).spreads || !same_place(other.origin, here.origin, held_place)) {
            continue;
        }
        Placed& held = here.back ? other : here;
        held.back = true;
        held.spreads = true;
        held.carried = false;
        if (&held == &other) {
            regroup(rdram, other, drawn_kept(other, camera), turning_camera[camera]);
        }
    }
    // A part that seemed to blink back as a part that didn't went, whichever of the two is drawn first, was carried by
    // their camera, and is drawn partway where it flew (the header says why). It has no say in whether it did.
    for (size_t i = 0; keep && paired && (i < others); i++) {
        Placed& other = placed[i];
        if (!other.keep) {
            continue;
        }
        if (!here.carried && carried_back(other, here)) {
            here.carried = true;
        }
        else if (!other.carried && carried_back(here, other)) {
            other.carried = true;
            regroup(rdram, other, drawn_kept(other, camera), turning_camera[camera]);
        }
    }
    if (keep && paired && !here.back) {
        bool flying = (flown_parts[camera] * 2) > paired_parts[camera];
        paired_parts[camera]++;
        turned_parts[camera] += turned ? 1 : 0;
        moved_parts[camera] += moved ? 1 : 0;
        flown_parts[camera] += flew ? 1 : 0;
        uint8_t turning_now = ((turned_parts[camera] * 2) > paired_parts[camera]) ? CAMERA_TURNED :
                              (((moved_parts[camera] * 2) > paired_parts[camera]) ? CAMERA_MOVED : STILL);
        bool flying_now = (flown_parts[camera] * 2) > paired_parts[camera];
        if ((turning_now != turning_camera[camera]) || (flying_now != flying)) {
            turning_camera[camera] = turning_now;
            for (size_t i = 0; i < placed_count; i++) {
                Placed& other = placed[i];
                if ((camera_of(other.id) == camera) && other.keep) {
                    regroup(rdram, other, drawn_kept(other, camera), turning_now);
                }
            }
        }
    }

    here.keep = keep;
    bool kept = drawn_kept(here, camera);
    if (!here.course) {
        at = wrap_tag(rdram, at, here, mtx, kept && paired && !here.own, steady, was_step, frame, list, list_bytes);
        kept = drawn_kept(here, camera);
    }
    GfxCommand enable;
    gEXEnable(&enable);
    MEM_W(0, at) = enable.values.word0;
    MEM_W(4, at) = enable.values.word1;
    at += 8;
    // A scrolled slot's part: the texture's size set as where its coordinates wrap, so the frame between takes a scroll
    // past the texture's edge as the step it is, not as the whole texture back. RT64 keeps one for the frame's draws, the
    // last set, and no other group interpolates texture coordinates.
    const Scroll* scroll = (here.wrap_id == 0) ? scroll_of(id) : nullptr;
    if ((scroll != nullptr) && (((int32_t)(list + list_bytes - at) - TAG_BYTES - 8) >= (list_bytes / 4))) {
        GfxCommand wrap;
        gEXSetTexcoordWrapPoint(&wrap, (int16_t)std::min(scroll->width * 4, 32767),
                                (int16_t)std::min(scroll->height * 4, 32767));
        MEM_W(0, at) = wrap.values.word0;
        MEM_W(4, at) = wrap.values.word1;
        at += 8;
    }
    here.group = at;
    if (here.wrap_id != 0) {
        group(rdram, at, here.wrap_id, kept, position_of(kept, STILL, STILL));
    }
    else {
        group(rdram, at, id, kept, position_of(kept, turning_camera[camera], here.jumped), here.spun,
              turning_camera[camera]);
    }
    at += 16;
    if (placed_count < PLACED) {
        part_placed = (int32_t)placed_count;
        placed[placed_count++] = here;
    }
    pushed = true;
    return at;
}

// Mario Party 1's Boo is drawn see-through (RM_AA_ZB_XLU_SURF, which tests depth but writes none), and his body overlaps
// itself in a thin strip from the corner of his mouth out to his outline: the cheek above the mouth in front of the
// side of his body below it. With no depth written, the strip is blended twice, and at a high resolution it is a line
// across Boo a pixel high, lighter or darker than his body by what is behind him (n64hub/mario-party-recomp#145: at the
// end of his talk on a board, as he fades). The N64 drew no such line: at its resolution the strip is under a pixel,
// and its coverage (CLR_ON_CVG) writes no colour where a triangle covers that little of a pixel, which RT64 doesn't
// emulate. So his body writes depth (Z_UPD in its render mode), and the farther layer, drawn after the nearer, fails
// RT64's depth test (LESS). In the scene he is the queue's last part drawn, so nothing drawn after him is hidden.
// His body's list is the model's own data in RDRAM, which the part's commands call (a gSPDisplayList at a KSEG0
// address). It is told by its commands below: its material (his combiner and render mode, the scene's lights) and the
// first vertices and triangles of his mesh, as other see-through models share the material. The word is set in place.
namespace {
    struct Command {
        uint32_t offset;
        uint32_t word0;
        uint32_t word1;
        // The bits of word1 told apart.
        uint32_t mask;
    };
    constexpr uint32_t Z_UPD = 0x20;
    constexpr uint32_t BOO_RENDER_MODE = 0x48;
    constexpr Command BOO_BODY[] = {
        { 0x00, 0xDB0A0000, 0x00000000, ~0u },     { 0x08, 0xDB0A0004, 0x00000000, ~0u },
        { 0x10, 0xDC080F0A, 0, 0 },                { 0x18, 0xD9FFFFFF, 0x00020000, ~0u },
        { 0x28, 0xFC127624, 0xFFEF93C9, ~0u },     { 0x38, 0xE2001E01, 0x00000001, ~0u },
        { BOO_RENDER_MODE, 0xE200001C, 0x005049D8, ~Z_UPD },
        { 0x50, 0xDB0A0048, 0x9FA1D200, ~0u },     { 0x60, 0xDB0A0000, 0xA1ACC800, ~0u },
        { 0xE0, 0x0100B016, 0x01000000, ~0u },     { 0xE8, 0x05000204, 0x00000000, ~0u },
        { 0xF0, 0x07020608, 0x0002080A, ~0u },
    };
    constexpr uint32_t BOO_BODY_BYTES = 0xF8;
    // How far into a part's commands its call to the body is looked for.
    constexpr uint32_t PART_BYTES = 64 * 8;

    bool kseg0(uint32_t address, uint32_t bytes) {
        return (address >= 0x80000000u) && (address <= 0x80800000u - bytes) && ((address & 7) == 0);
    }

    bool boo_body(uint8_t* rdram, uint32_t list) {
        for (const Command& command : BOO_BODY) {
            gpr at = (gpr)(int32_t)(list + command.offset);
            if (((uint32_t)MEM_W(0, at) != command.word0) ||
                ((((uint32_t)MEM_W(4, at)) & command.mask) != (command.word1 & command.mask))) {
                return false;
            }
        }
        return true;
    }

    void boo_writes_depth(uint8_t* rdram, gpr from, gpr to) {
        uint32_t start = (uint32_t)from, end = (uint32_t)to;
        if (!kseg0(start, 0) || (end <= start) || ((end - start) > PART_BYTES)) {
            return;
        }
        for (uint32_t at = start; at < end; at += 8) {
            uint32_t word0 = (uint32_t)MEM_W(0, (gpr)(int32_t)at), word1 = (uint32_t)MEM_W(4, (gpr)(int32_t)at);
            if (((word0 >> 24) != 0xDE) || !kseg0(word1, BOO_BODY_BYTES) || !boo_body(rdram, word1)) {
                continue;
            }
            gpr mode = (gpr)(int32_t)(word1 + BOO_RENDER_MODE + 4);
            MEM_W(0, mode) = (int32_t)((uint32_t)MEM_W(0, mode) | Z_UPD);
        }
    }
}

// Mario Party 3's Millennium Star has two pupils, each a quad over his body with a 16x16 texture: a black disc with a
// grey rim, a white crescent of highlight and a see-through border (CI4, its palette's entries with alpha 0 white and
// light grey). It is drawn in the render mode for cut-out textures, G_RM_AA_ZB_TEX_EDGE: its texture's alpha is its
// coverage (ALPHA_CVG_SEL, CVG_X_ALPHA), and the N64 blends only the pixels it covers in part, by that coverage, with
// what is under them, so the disc's edge fades into his body. RT64 draws such a mode unblended: every pixel whose
// alpha is an eighth or more is drawn whole. At a high resolution the filtered edge, where the disc's colours mix with
// the border's white and light grey, is drawn solid: a jagged outline and grey streaks around the highlight
// (n64hub/mario-party-3-recomp#171: his eyes blurry on the board maps, round and sharp on an emulator). So his pupils
// are drawn blended by their alpha (FORCE_BL in their render mode), which RT64 draws as the N64's edge: the disc
// whole, its edge faded into his body, the border gone. His body is drawn before them, so what they blend with is it.
// A pupil is told by its texture: a part's commands call a list that loads it (its gDPSetTextureImage of a CI texture,
// at a KSEG0 address, whose 128 bytes are the pupil's) and then the list of its material and quad, whose render mode
// (at PUPIL_RENDER_MODE) is TEX_EDGE. The word is set in place, as the model's data in RDRAM is drawn again each frame.
namespace {
    constexpr uint32_t FORCE_BL = 0x4000;
    // G_RM_AA_ZB_TEX_EDGE | G_RM_AA_ZB_TEX_EDGE2, as a gDPSetRenderMode's word1.
    constexpr uint32_t TEX_EDGE = 0x00553078;
    constexpr uint32_t SET_RENDER_MODE = 0xE200001C;
    constexpr uint32_t PUPIL_RENDER_MODE = 0x38;
    // gDPSetTextureImage of a CI texture loaded as 16-bit texels (a CI4 texture's gDPLoadBlock).
    constexpr uint32_t SET_CI_TEXTURE = 0xFD500000;
    // How far into a list its texture's gDPSetTextureImage is looked for.
    constexpr uint32_t PUPIL_LOAD_BYTES = 16 * 8;
    constexpr uint32_t PUPIL_TEXTURE[] = {
        0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000123u, 0x32100000u, 0x00001456u, 0x65410000u,
        0x00014666u, 0x66641000u, 0x00025566u, 0x66652000u, 0x00078756u, 0x66667000u, 0x009A7BA6u, 0x6666A900u,
        0x009ABC76u, 0x6666A900u, 0x00047DB5u, 0x56664000u, 0x00028BDAu, 0x86682000u, 0x000138EBu, 0xEA831000u,
        0x0000138Au, 0xA8310000u, 0x00000123u, 0x32100000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    };

    bool loads_pupil(uint8_t* rdram, uint32_t list) {
        for (uint32_t at = list; at < list + PUPIL_LOAD_BYTES; at += 8) {
            uint32_t word0 = (uint32_t)MEM_W(0, (gpr)(int32_t)at);
            if ((word0 >> 24) == 0xDF) {
                return false;
            }
            if (word0 != SET_CI_TEXTURE) {
                continue;
            }
            uint32_t texture = (uint32_t)MEM_W(4, (gpr)(int32_t)at);
            if (!kseg0(texture, sizeof(PUPIL_TEXTURE))) {
                return false;
            }
            for (size_t i = 0; i < sizeof(PUPIL_TEXTURE) / sizeof(PUPIL_TEXTURE[0]); i++) {
                if ((uint32_t)MEM_W((int32_t)(i * 4), (gpr)(int32_t)texture) != PUPIL_TEXTURE[i]) {
                    return false;
                }
            }
            return true;
        }
        return false;
    }

    void pupils_blend(uint8_t* rdram, gpr from, gpr to) {
        uint32_t start = (uint32_t)from, end = (uint32_t)to;
        if (!kseg0(start, 0) || (end <= start) || ((end - start) > PART_BYTES)) {
            return;
        }
        bool pupil = false;
        for (uint32_t at = start; at < end; at += 8) {
            uint32_t word0 = (uint32_t)MEM_W(0, (gpr)(int32_t)at), word1 = (uint32_t)MEM_W(4, (gpr)(int32_t)at);
            if (((word0 >> 24) != 0xDE) || !kseg0(word1, PUPIL_LOAD_BYTES)) {
                continue;
            }
            if (loads_pupil(rdram, word1)) {
                pupil = true;
                continue;
            }
            if (!pupil) {
                continue;
            }
            pupil = false;
            gpr mode = (gpr)(int32_t)(word1 + PUPIL_RENDER_MODE);
            if (((uint32_t)MEM_W(0, mode) == SET_RENDER_MODE) && (((uint32_t)MEM_W(4, mode) & ~FORCE_BL) == TEX_EDGE)) {
                MEM_W(4, mode) = (int32_t)(TEX_EDGE | FORCE_BL);
            }
        }
    }
}

// Mario Party 1's Crane Game draws the claw's shadow on what lies under the claw as each of those parts again
// (mp_model_again below), a decal with the shadow's texture projected on it from straight above. RT64 draws a decal
// where its depth is within a tolerance of what was drawn there: the depth it changes across one of the N64's pixels,
// which is large on a face seen almost edge on. So a part's faces seen so, behind another's, drew the shadow through
// the faces in front of them, in strips a fraction of the N64's pixel wide: dark lines at a high resolution, and nothing
// at the N64's own. The green pipe's inner walls and stem, under its rim and inside the stem 11 units under its face,
// drew them down the pipe and inside it (n64hub/mario-party-recomp#109, at 3840x2160; #320, at 4096x2160), and a
// character's parts across the character under the claw, a leg's through the shoe in front of it and an arm's through
// the body (#320). Each part's draw again is a test of depth instead (the decal's render mode with Z_CMP's ZMODE_XLU,
// which RT64 draws where it is nearer than what was drawn there), at a projection that puts it SHADOW_NEARER nearer:
// the game's own, but for its depth's column, so it covers the pixels the part covers and lies just in front of the
// part's faces, and behind whatever is in front of them. The projection's floats go in the display list, which
// branches past them; the projection is pushed, loaded (gEXMatrixFloat), the part's lists called, the projection
// popped, and the render mode set back. The draw again is told by the render mode and projection it is drawn at, the
// last set before it: the shadow's pass sets them once, before its first part, and each part after it is drawn at the
// ones its first part's draw found.
namespace {
    // gbi.h's (F3DEX2's) commands, and render mode bits, the draw is made of (and its calls, above).
    constexpr uint32_t SET_RENDER_MODE_WORD = 0xE200001C;
    constexpr uint32_t G_MTX_PROJECTION_LOAD = 0xDA380007;
    constexpr uint32_t ZMODE_MASK = 0x0C00;
    constexpr uint32_t ZMODE_XLU = 0x0800;
    constexpr uint32_t ZMODE_DEC = 0x0C00;
    constexpr uint32_t Z_CMP = 0x0010;
    // gEXMatrixFloat's parameters: as gSPMatrix's, G_MTX_PROJECTION | G_MTX_LOAD, with G_MTX_PUSH's bit turned.
    constexpr uint8_t PROJECTION_LOAD = 0x07;
    // How much nearer the draw is put, in the projection's depth (-1 to 1): about a unit of the Crane Game's at the
    // pipe from its overview camera, 2,000 away, where a unit is 4.4e-5, and a tenth of one at 600; hundreds of a
    // float's steps there, and a tenth of the pipe's wall or less.
    constexpr float SHADOW_NEARER = 1.0f / 32768.0f;
    // How far back from the draw the render mode and projection are looked for: the shadow's pass sets its render mode
    // 14 commands before its first part, its projection 7.
    constexpr int SHADOW_REACH = 32;
    // Commands the draw takes before the part's lists: gEXEnable, the render mode, the branch, the projection (8), its
    // push and its load (2); and after them: the pop and the render mode set back.
    constexpr int SHADOW_BEFORE = 14;
    constexpr int SHADOW_AFTER = 2;
    // The most lists a part's draw again calls that are drawn so: the game's calls one.
    constexpr int SHADOW_CALLS = 4;
    // The draw again's start (after mp_model_again's tag), the display list's, and the game's frame, for shadow_tested.
    gpr again_from = 0;
    gpr again_list = 0;
    int32_t again_list_bytes = 0;
    int32_t again_frame = 0;
    // The render mode and projection the last part's draw was drawn at, where that draw ended, and in which frame.
    uint32_t pass_mode = 0;
    uint32_t pass_projection = 0;
    uint32_t pass_end = 0;
    int32_t pass_frame = 0;
    bool passed = false;

    // A part's draw again, from `from` to `at`, drawn as above after `at`: where it moves the list's next command to.
    // Its calls are moved there, and what comes before the first of them (the part's gSPMatrix) left where it is; a
    // draw with anything but calls after its first call is left a decal.
    gpr shadow_tested(uint8_t* rdram, gpr from, gpr at, gpr list, int32_t list_bytes, int32_t frame) {
        uint32_t start = (uint32_t)from, end = (uint32_t)at;
        if (!kseg0(start, 0) || (end <= start) || ((end - start) > PART_BYTES) || ((uint32_t)list > start)) {
            return at;
        }
        uint32_t calls[SHADOW_CALLS];
        int count = 0;
        for (uint32_t c = start; c < end; c += 8) {
            uint32_t word0 = (uint32_t)MEM_W(0, (gpr)(int32_t)c), word1 = (uint32_t)MEM_W(4, (gpr)(int32_t)c);
            if ((word0 == G_DL) && kseg0(word1, 8)) {
                if (count == SHADOW_CALLS) {
                    return at;
                }
                calls[count++] = c;
            }
            else if ((count > 0) && (word0 != NOOP)) {
                return at;
            }
        }
        const int commands_count = SHADOW_BEFORE + count + SHADOW_AFTER;
        if ((count == 0) || (((int32_t)(list + list_bytes - at) - commands_count * 8) < (list_bytes / 4))) {
            return at;
        }
        // Looked for back to the last part's draw, in this frame's list, and taken from it where not set since.
        const bool after_pass = passed && (pass_frame == frame) && (pass_end >= (uint32_t)list) && (pass_end <= start);
        const uint32_t floor = after_pass ? pass_end : (uint32_t)list;
        uint32_t mode = 0, projection = 0;
        bool moded = false;
        for (int i = 1; (i <= SHADOW_REACH) && ((start - 8 * i) >= floor) && (!moded || (projection == 0)); i++) {
            gpr c = (gpr)(int32_t)(start - 8 * i);
            uint32_t word0 = (uint32_t)MEM_W(0, c), word1 = (uint32_t)MEM_W(4, c);
            if ((word0 == SET_RENDER_MODE_WORD) && !moded) {
                mode = word1;
                moded = true;
            }
            else if ((word0 == G_MTX_PROJECTION_LOAD) && (projection == 0)) {
                projection = word1;
            }
        }
        if (after_pass) {
            if (!moded) {
                mode = pass_mode;
                moded = true;
            }
            if (projection == 0) {
                projection = pass_projection;
            }
        }
        // The projection's address a physical one (segment 0), as RT64 reads it (24 bits).
        if (!moded || ((mode & ZMODE_MASK) != ZMODE_DEC) || ((mode & Z_CMP) == 0) || (projection == 0) ||
            (projection >= 0x01000000u) || ((projection & 7) != 0)) {
            return at;
        }
        gpr matrix = (gpr)(int32_t)(0x80000000u | projection);
        float elements[16];
        for (int i = 0; i < 16; i++) {
            elements[i] = element(rdram, matrix, i);
        }
        // A point v goes to v P (a row vector): its depth, z / w, made z / w - SHADOW_NEARER.
        for (int r = 0; r < 4; r++) {
            elements[r * 4 + 2] -= SHADOW_NEARER * elements[r * 4 + 3];
        }
        GfxCommand commands[SHADOW_BEFORE + SHADOW_CALLS + SHADOW_AFTER];
        gEXEnable(&commands[0]);
        commands[1].values.word0 = SET_RENDER_MODE_WORD;
        commands[1].values.word1 = (mode & ~ZMODE_MASK) | ZMODE_XLU;
        uint32_t floats = end + 3 * 8;
        commands[2].values.word0 = G_DL_BRANCH;
        commands[2].values.word1 = floats + 8 * 8;
        for (int i = 0; i < 8; i++) {
            std::memcpy(&commands[3 + i].values.word0, &elements[i * 2], 4);
            std::memcpy(&commands[3 + i].values.word1, &elements[i * 2 + 1], 4);
        }
        gEXPushProjectionMatrix(&commands[11]);
        gEXMatrixFloat(&commands[12], floats, PROJECTION_LOAD);
        for (int i = 0; i < count; i++) {
            gpr call = (gpr)(int32_t)calls[i];
            commands[SHADOW_BEFORE + i].values.word0 = G_DL;
            commands[SHADOW_BEFORE + i].values.word1 = (uint32_t)MEM_W(4, call);
            MEM_W(0, call) = NOOP;
            MEM_W(4, call) = NOOP;
        }
        gEXPopProjectionMatrix(&commands[SHADOW_BEFORE + count]);
        commands[SHADOW_BEFORE + count + 1].values.word0 = SET_RENDER_MODE_WORD;
        commands[SHADOW_BEFORE + count + 1].values.word1 = mode;
        for (int i = 0; i < commands_count; i++) {
            MEM_W(0, at) = commands[i].values.word0;
            MEM_W(4, at) = commands[i].values.word1;
            at += 8;
        }
        pass_mode = mode;
        pass_projection = projection;
        pass_end = (uint32_t)at;
        pass_frame = frame;
        passed = true;
        return at;
    }
}

// Mario Party 2's Filet Relay has a banner over its igloo's door, a quad strip with ropes at its top corners. The
// igloo's list draws the face around the door and then the banner, on the same plane (their depths a float's rounding
// apart). The N64 draws a pixel nearer than what is there by its depth's slope (dz), so the later banner always wins
// over the face: the banner whole, with its bowed top and the ropes' ends. RT64 draws only what is strictly nearer, so
// which of the two wins depends on that rounding, a little different each frame: the banner's top cut straight and
// the ropes gone, the cut jumping from one frame to the next, and at a high resolution more so
// (n64hub/mario-party-2-recomp#202). So the banner is drawn at a modelview that puts it a BANNER_NEARER part of its
// distance nearer the eye: the part's own, scaled toward the eye, so it lands on the same pixels with a nearer depth.
// Its list is not one of its own, so the part's call to the igloo's list calls a copy of it made in the frame's display
// list instead: the igloo's commands up to the banner, then the banner's own in the igloo's list (to its end) at that
// modelview, pushed and popped around them, in the same place as the game's. The igloo's list is told by its vertex loads (segment-relative, as the
// model loads them) and the banner's commands below.
namespace {
    // A command at an offset into a list, its two words.
    struct Words {
        uint32_t offset;
        uint32_t word0;
        uint32_t word1;
    };
    // Each offset from the banner's first command, its gDPSetTextureImage (whose address is the model's).
    constexpr Words IGLOO_BANNER[] = {
        { 0x000, 0xFD100000, 0 },          { 0x068, 0x01010020, 0x010033D0 }, { 0x070, 0x07000204, 0x00000406 },
        { 0x078, 0x07080A0C, 0x00080C0E }, { 0x080, 0x07101214, 0x00101416 }, { 0x088, 0x07181016, 0x0018161A },
        { 0x090, 0x071C181A, 0x001C1A1E }, { 0x098, 0xD9FFFFFF, 0x00020000 }, { 0x0A0, 0xDF000000, 0x00000000 },
    };
    // The face's three vertex loads before it.
    constexpr Words IGLOO_FACE[] = {
        { 0x0E8, 0x0101D03A, 0x01002F60 }, { 0x098, 0x01020040, 0x01003130 }, { 0x048, 0x0100A014, 0x01003330 },
    };
    constexpr uint32_t BANNER_VERTICES = 0x068;
    constexpr uint32_t BANNER_BYTES = 0x0A8;
    // How far into the igloo's list the banner is looked for, in commands.
    constexpr uint32_t IGLOO_COMMANDS = 128;
    // Commands the copy takes after the igloo's: gEXEnable, the modelview's load and push (2), the banner's call, the pop
    // and the end; and the branch past the copy and the modelview's floats (8).
    constexpr int32_t BANNER_COMMANDS = 6 + 1 + 8;
    // gSPMatrix(G_MTX_MODELVIEW | G_MTX_LOAD), the part's own; gEXMatrixFloat's parameters for G_MTX_MODELVIEW |
    // G_MTX_LOAD | G_MTX_PUSH (as gSPMatrix's, G_MTX_PUSH's bit turned); and gSPPopMatrix(G_MTX_MODELVIEW).
    constexpr uint32_t G_MTX_MODELVIEW_LOAD = 0xDA380003;
    constexpr uint8_t MODELVIEW_LOAD_PUSH = 0x02;
    constexpr uint32_t G_POPMTX_MODELVIEW = 0xD8380002;
    // How much nearer the banner is put, a part of its distance: at the igloo, 400 away, under half a unit.
    constexpr float BANNER_NEARER = 1.0f / 1024.0f;

    // Whether the list at `list` loads or pops no matrix in its first `commands` (or to its end).
    bool matrix_free(uint8_t* rdram, uint32_t list, uint32_t commands) {
        if (!kseg0(list, commands * 8)) {
            return false;
        }
        for (uint32_t i = 0; i < commands; i++) {
            uint32_t op = (uint32_t)MEM_W(0, (gpr)(int32_t)(list + 8 * i)) >> 24;
            if ((op == G_MTX_COMMAND) || (op == 0xD8)) {
                return false;
            }
            if (op == 0xDF) {
                return true;
            }
        }
        return true;
    }

    // Where the igloo's banner starts in the list at `list`, or 0.
    uint32_t igloo_banner(uint8_t* rdram, uint32_t list) {
        for (uint32_t i = 0; i < IGLOO_COMMANDS; i++) {
            uint32_t at = list + 8 * i;
            uint32_t word0 = (uint32_t)MEM_W(0, (gpr)(int32_t)at);
            if ((word0 >> 24) == 0xDF) {
                return 0;
            }
            if ((word0 != IGLOO_BANNER[1].word0) || ((uint32_t)MEM_W(4, (gpr)(int32_t)at) != IGLOO_BANNER[1].word1) ||
                (at < list + BANNER_VERTICES + IGLOO_FACE[0].offset)) {
                continue;
            }
            uint32_t banner = at - BANNER_VERTICES;
            for (const Words& command : IGLOO_BANNER) {
                gpr c = (gpr)(int32_t)(banner + command.offset);
                if (((uint32_t)MEM_W(0, c) != command.word0) ||
                    ((command.word1 != 0) && ((uint32_t)MEM_W(4, c) != command.word1))) {
                    return 0;
                }
            }
            for (const Words& command : IGLOO_FACE) {
                gpr c = (gpr)(int32_t)(banner - command.offset);
                if (((uint32_t)MEM_W(0, c) != command.word0) || ((uint32_t)MEM_W(4, c) != command.word1)) {
                    return 0;
                }
            }
            return banner;
        }
        return 0;
    }

    // The part's call to the igloo's list, from `from` to *gfx, made a call to its copy as above, at *gfx.
    void banner_nearer(uint8_t* rdram, gpr from, gpr gfx, gpr list, int32_t list_bytes) {
        uint32_t start = (uint32_t)from, end = (uint32_t)MEM_W(0, gfx);
        if (!kseg0(start, 0) || !kseg0(end, 0) || (end <= start) || ((end - start) > PART_BYTES) ||
            ((uint32_t)list > start)) {
            return;
        }
        gpr call = 0;
        uint32_t igloo = 0, banner = 0;
        for (uint32_t c = start; c < end; c += 8) {
            uint32_t word0 = (uint32_t)MEM_W(0, (gpr)(int32_t)c), word1 = (uint32_t)MEM_W(4, (gpr)(int32_t)c);
            if ((word0 == G_DL) && kseg0(word1, IGLOO_COMMANDS * 8 + BANNER_BYTES) &&
                ((banner = igloo_banner(rdram, word1)) != 0)) {
                call = (gpr)(int32_t)c;
                igloo = word1;
                break;
            }
        }
        if (call == 0) {
            return;
        }
        int32_t head = (int32_t)(banner - igloo) / 8;
        if (((int32_t)(list + list_bytes - end) - (head + BANNER_COMMANDS) * 8) < (list_bytes / 4)) {
            return;
        }
        // The part's modelview, the last loaded before the call, and nothing between it and the banner that loads or
        // pops another. It takes a point to the camera's space, the eye at its origin, the projection applied after it.
        // Its address is physical, as RT64 reads it.
        uint32_t modelview = 0;
        for (uint32_t c = start; c < (uint32_t)call; c += 8) {
            uint32_t word0 = (uint32_t)MEM_W(0, (gpr)(int32_t)c), word1 = (uint32_t)MEM_W(4, (gpr)(int32_t)c);
            if ((word0 >> 24) == G_MTX_COMMAND) {
                modelview = (word0 == G_MTX_MODELVIEW_LOAD) ? word1 : 0;
            }
            else if (((word0 >> 24) == 0xD8) || ((word0 == G_DL) && !matrix_free(rdram, word1, IGLOO_COMMANDS))) {
                modelview = 0;
            }
        }
        if ((modelview == 0) || ((modelview & 0xFF000000u) != 0) || ((modelview & 7) != 0) ||
            !matrix_free(rdram, igloo, (uint32_t)head)) {
            return;
        }
        gpr matrix = (gpr)(int32_t)(0x80000000u | modelview);
        float elements[16];
        for (int i = 0; i < 16; i++) {
            elements[i] = element(rdram, matrix, i);
        }
        // A point v goes to v M (a row vector), the camera's space, the eye at its origin: scaled toward the eye, it is
        // drawn where it was, a little nearer.
        for (int r = 0; r < 4; r++) {
            for (int c = 0; c < 3; c++) {
                elements[r * 4 + c] *= 1.0f - BANNER_NEARER;
            }
        }
        uint32_t copy = end + 8;
        uint32_t floats = copy + (head + 6) * 8;
        gpr at = (gpr)(int32_t)end;
        auto put = [&](uint32_t word0, uint32_t word1) {
            MEM_W(0, at) = (int32_t)word0;
            MEM_W(4, at) = (int32_t)word1;
            at += 8;
        };
        put(G_DL_BRANCH, floats + 8 * 8);
        for (int32_t i = 0; i < head; i++) {
            gpr c = (gpr)(int32_t)(igloo + 8 * i);
            put((uint32_t)MEM_W(0, c), (uint32_t)MEM_W(4, c));
        }
        GfxCommand commands[3];
        gEXEnable(&commands[0]);
        gEXMatrixFloat(&commands[1], floats, MODELVIEW_LOAD_PUSH);
        for (int i = 0; i < 3; i++) {
            put(commands[i].values.word0, commands[i].values.word1);
        }
        put(G_DL, banner);
        put(G_POPMTX_MODELVIEW, 64);
        put(0xDF000000u, 0);
        for (int i = 0; i < 8; i++) {
            uint32_t word0, word1;
            std::memcpy(&word0, &elements[i * 2], 4);
            std::memcpy(&word1, &elements[i * 2 + 1], 4);
            put(word0, word1);
        }
        MEM_W(4, call) = (int32_t)copy;
        MEM_W(0, gfx) = (int32_t)at;
    }
}

// Mario Party 3's Millennium Star comes down at a board's opening in a rain of sparkles, and above 30 fps the sparkles
// moved at the game's 30 while the Star and the board went smoothly (seen at Chilly Waters' opening at 60 fps). The game
// draws the sparkles in five batches, each a part of its own through one matrix that hardly moves: each frame it writes
// every sparkle's three corners (a triangle, its own three vertices) to a vertex buffer of the frame's (segment 1), and
// the part calls a list of its own that loads them from there a few triangles at a time. RT64 interpolates a group's
// matrix and, where asked, its vertices by their index, but a part's group can't ask for its vertices: a sparkle shrinks
// to nothing where it falls and its slot then starts a new one at full size elsewhere, which those vertices would draw
// in the frames between as a streak from one to the other. So the part's call to that list is made the list's own
// commands in the frame's display list instead, each sparkle in a group of its own: its own ID (SPARKLE_ID_BASE, its
// batch's place in sparkle_batches and its triangle's number in the list), its part's group's components with its
// vertices interpolated as well, and the part's matrix loaded again inside it, as RT64 takes a group's matrix from the
// loads made in it. A sparkle that jumped is drawn at its new corners in the frames between, its vertices not
// interpolated: one that grew (each shrinks the whole of its life, from 67 of the game's units across to nothing, by 4
// to 6 a frame) or that moved SPARKLE_FAR times its size or more (going on, they move 7 to 38 a frame, at most 6.5
// times their size as they go out). The list is told by its commands: vertex loads from segment 1, at the first index
// and a multiple of three, each triangle three of them in a row from a multiple of three, at least SPARKLE_FEWEST
// triangles, and else only commands that set modes, colours and lights (the Star's own list loads up to 47 vertices
// at a time with shared corners, and is left alone).
//
// Snowball Summit's falling snow is drawn the same way, 256 flakes in one list, and moved at 30 fps too. That many
// groups a frame, each with a matrix of its own, would cost more than it needs: the list loads every flake's vertices
// each frame in the same order, so past SPARKLE_TRIANGLES triangles the whole list is one group with its vertices
// interpolated by their index, and only the flakes that jumped are left out of it and drawn after it in a second group,
// at their new corners (their vertices are still loaded in the first, which keeps the others' indices). A flake falls 7
// to 8 units a frame and turns as it falls (its size grows at most 1.19 times a frame); one that lands shrinks to
// nothing, and starts again at the top from no size, two or three a frame, which is one that grew.
namespace {
    constexpr uint32_t SPARKLE_ID_BASE = 0x02000000;
    constexpr int SPARKLE_TRIANGLE_BITS = 6;
    constexpr int32_t SPARKLE_TRIANGLES = 1 << SPARKLE_TRIANGLE_BITS;
    constexpr int32_t SPARKLE_BATCHES = 32;
    constexpr int32_t SPARKLE_FEWEST = 8;
    // The most triangles a list drawn as one group has (snow), and its groups' IDs, past the sparkles' own: its batch's
    // place, and whether it is the group of those that jumped.
    constexpr int32_t SNOW_TRIANGLES = 256;
    constexpr uint32_t SNOW_ID_BASE = SPARKLE_ID_BASE + 0x1000;
    static_assert((SPARKLE_BATCHES << SPARKLE_TRIANGLE_BITS) <= 0x1000);
    // How far into the list its end is looked for, in commands.
    constexpr uint32_t SPARKLE_COMMANDS = 1024;
    constexpr float SPARKLE_GROWN = 1.25f;
    constexpr float SPARKLE_FAR = 8.0f;
    // A sparkle's commands: its group (two), the matrix's load, its three vertices' load (gsSPVertex(segment 1, 3, 0)),
    // its triangle and the group's pop.
    constexpr uint32_t SPARKLE_BYTES = 6 * 8;
    constexpr uint32_t G_SETSEGMENT_1 = 0xDB060004;
    constexpr uint32_t VERTICES_THREE = 0x01003006;
    constexpr uint32_t TRIANGLE_FIRST = 0x05000204;

    struct Sparkle {
        bool drawn = false;
        bool jumped = false;
        int32_t frame = 0;
        float corners[9] = {};
    };
    // A part's sparkles by its ID, the frame it was last drawn in and each sparkle's corners then.
    struct SparkleBatch {
        bool used = false;
        uint32_t id = 0;
        int32_t frame = 0;
        Sparkle sparkles[SNOW_TRIANGLES];
    };
    SparkleBatch sparkle_batches[SPARKLE_BATCHES];

    // Which sparkle a triangle's indices (gSP1Triangle's, each doubled, in the low 24 bits) draw, of a load of `count`
    // vertices: three in a row from a multiple of three. Or -1.
    int32_t sparkle_of(uint32_t word, uint32_t count) {
        uint32_t a = (word >> 16) & 0xFF, b = (word >> 8) & 0xFF, c = word & 0xFF;
        if (((a | b | c) & 1) || ((a / 2) % 3 != 0) || (b != a + 2) || (c != a + 4) || ((c / 2) >= count)) {
            return -1;
        }
        return (int32_t)(a / 6);
    }

    // Whether a list's command (its first word's opcode, F3DEX2's) only sets modes, colours or lights.
    bool sparkle_setting(uint32_t word0) {
        uint32_t op = word0 >> 24;
        if (op == 0xDB) {
            return ((word0 >> 16) & 0xFF) != 0x06;
        }
        if (op == 0xDC) {
            return ((word0 & 0xFF) == 0x0A) || ((word0 & 0xFF) == 0x08);
        }
        return (op == 0x00) || (op == 0xD7) || (op == 0xD9) || (op == 0xE2) || (op == 0xE3) || (op == 0xE7) ||
               ((op >= 0xE6) && (op != 0xF1));
    }

    float longest_edge(const float* corners) {
        float longest = 0.0f;
        for (int i = 0; i < 3; i++) {
            const float* a = corners + i * 3;
            const float* b = corners + ((i + 1) % 3) * 3;
            longest = std::max(longest, std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) +
                                                  (a[2] - b[2]) * (a[2] - b[2])));
        }
        return longest;
    }

    bool sparkle_jumped(const float* was, const float* now) {
        float was_edge = longest_edge(was), now_edge = longest_edge(now);
        if (now_edge > (was_edge * SPARKLE_GROWN + 1.0f)) {
            return true;
        }
        float moved = 0.0f;
        for (int c = 0; c < 3; c++) {
            float step = ((now[c] + now[3 + c] + now[6 + c]) - (was[c] + was[3 + c] + was[6 + c])) / 3.0f;
            moved += step * step;
        }
        float far = SPARKLE_FAR * std::max(was_edge, now_edge);
        return moved > (far * far);
    }

    // The part's call to a sparkles' list, the last of its commands, made the list's own commands as above, at the call.
    void split_sparkles(uint8_t* rdram, gpr gfx) {
        if (!pushed || (part_placed < 0) || (part_start == 0)) {
            return;
        }
        Placed& part = placed[part_placed];
        uint32_t start = (uint32_t)part_start, end = (uint32_t)MEM_W(0, gfx), list = (uint32_t)part_list;
        if ((part.wrap_id != 0) || (part.sparkles != 0) || (start < list) || (end < start + 16) ||
            ((end - start) > PART_BYTES) || ((sparkle_group_count + SPARKLE_TRIANGLES) > SPARKLE_GROUPS)) {
            return;
        }
        gpr call = (gpr)(int32_t)(end - 8);
        uint32_t mesh = (uint32_t)MEM_W(4, call);
        if (((uint32_t)MEM_W(0, call) != G_DL) || !kseg0(mesh, 8)) {
            return;
        }
        // The part's modelview and segment 1, the last set before the call, and nothing between that loads or pops
        // another matrix.
        uint32_t modelview = 0, segment = 0;
        for (uint32_t c = start; c < (uint32_t)call; c += 8) {
            uint32_t word0 = (uint32_t)MEM_W(0, (gpr)(int32_t)c), word1 = (uint32_t)MEM_W(4, (gpr)(int32_t)c);
            if ((word0 >> 24) == G_MTX_COMMAND) {
                modelview = (word0 == G_MTX_MODELVIEW_LOAD) ? word1 : 0;
            }
            else if (word0 == G_SETSEGMENT_1) {
                segment = word1;
            }
            else if (((word0 >> 24) == 0xD8) || ((word0 == G_DL) && !matrix_free(rdram, word1, SPARKLE_COMMANDS))) {
                modelview = 0;
            }
        }
        if ((modelview == 0) || (segment == 0) || ((segment & 0x7F000000u) != 0)) {
            return;
        }
        uint32_t base = 0x80000000u | segment;
        // The list told and the room it takes: its commands, the sparkles' and the matrix loaded again after them.
        uint32_t settings = 0, loads = 0;
        int32_t triangles = 0;
        uint32_t count = 0;
        bool ended = false;
        for (uint32_t i = 0; i < SPARKLE_COMMANDS; i++) {
            uint32_t c = mesh + 8 * i;
            if (!kseg0(c, 8)) {
                return;
            }
            uint32_t word0 = (uint32_t)MEM_W(0, (gpr)(int32_t)c), word1 = (uint32_t)MEM_W(4, (gpr)(int32_t)c);
            uint32_t op = word0 >> 24;
            if (op == 0xDF) {
                ended = true;
                break;
            }
            if (op == 0x01) {
                count = (word0 >> 12) & 0xFF;
                if (((word1 >> 24) != 1) || (count == 0) || ((count % 3) != 0) || ((word0 & 0xFF) != (count * 2)) ||
                    !kseg0(base + (word1 & 0xFFFFFF), count * 16)) {
                    return;
                }
                loads++;
                continue;
            }
            if ((op == 0x05) || (op == 0x06)) {
                for (int w = 0; w < ((op == 0x06) ? 2 : 1); w++) {
                    if (sparkle_of(w ? word1 : word0, count) < 0) {
                        return;
                    }
                    triangles++;
                }
                continue;
            }
            if (!sparkle_setting(word0)) {
                return;
            }
            settings++;
        }
        // Snow's at most: a group (two), its matrix and its pop twice, the settings twice, the loads, and each triangle
        // or, of one that jumped, its load and triangle.
        const bool snow = triangles > SPARKLE_TRIANGLES;
        const uint32_t bytes = 8 + (snow ? 2 * 4 * 8 + 2 * 8 * settings + 8 * loads + 16 * (uint32_t)triangles
                                         : 8 * settings + SPARKLE_BYTES * (uint32_t)triangles);
        if (!ended || (triangles < SPARKLE_FEWEST) || (triangles > SNOW_TRIANGLES) ||
            (((int64_t)list + part_list_bytes - ((int64_t)(uint32_t)call + bytes) - TAG_BYTES) < (part_list_bytes / 4))) {
            return;
        }
        // Its batch, by its part's ID: one drawn twice in a frame is left alone, and one new takes a batch not drawn in
        // the frame before (the oldest), so no sparkle's ID is paired with another part's.
        SparkleBatch* batch = nullptr;
        SparkleBatch* oldest = nullptr;
        for (SparkleBatch& b : sparkle_batches) {
            if (b.used && (b.id == part.id)) {
                batch = &b;
                break;
            }
            if ((!b.used || (b.frame < push_frame - 1)) &&
                ((oldest == nullptr) || !b.used || (oldest->used && (b.frame < oldest->frame)))) {
                oldest = &b;
            }
        }
        if ((batch != nullptr) && (batch->frame == push_frame)) {
            return;
        }
        if (batch == nullptr) {
            if (oldest == nullptr) {
                return;
            }
            batch = oldest;
            *batch = SparkleBatch{};
            batch->used = true;
            batch->id = part.id;
        }
        batch->frame = push_frame;
        const uint32_t number = (uint32_t)(batch - sparkle_batches);
        gpr at = call;
        auto put = [&](uint32_t word0, uint32_t word1) {
            MEM_W(0, at) = (int32_t)word0;
            MEM_W(4, at) = (int32_t)word1;
            at += 8;
        };
        GfxCommand pop;
        gEXPopMatrixGroup(&pop, MODELVIEW);
        auto open = [&](uint32_t id, bool jumped) {
            sparkle_group(rdram, part.group, at, id, jumped);
            sparkle_groups[sparkle_group_count++] = SparkleGroup{ at, id, jumped };
            at += 16;
            put(G_MTX_MODELVIEW_LOAD, modelview);
        };
        // The list's commands in order: `setting` with each that isn't a load or a triangle, `load` with each load and
        // `triangle` with each triangle's number, its first vertex's place in segment 1 and its indices.
        auto walk = [&](auto setting, auto load, auto triangle) {
            int32_t t = 0;
            uint32_t vertices = 0, loaded = 0;
            for (uint32_t c = mesh;; c += 8) {
                uint32_t word0 = (uint32_t)MEM_W(0, (gpr)(int32_t)c), word1 = (uint32_t)MEM_W(4, (gpr)(int32_t)c);
                uint32_t op = word0 >> 24;
                if (op == 0xDF) {
                    break;
                }
                if (op == 0x01) {
                    loaded = (word0 >> 12) & 0xFF;
                    vertices = word1;
                    load(word0, word1);
                }
                else if ((op == 0x05) || (op == 0x06)) {
                    for (int w = 0; w < ((op == 0x06) ? 2 : 1); w++, t++) {
                        uint32_t indices = w ? word1 : word0;
                        triangle(t, vertices + (uint32_t)sparkle_of(indices, loaded) * 3 * 16, indices & 0xFFFFFF);
                    }
                }
                else {
                    setting(word0, word1);
                }
            }
        };
        auto nothing = [](uint32_t, uint32_t) {};
        int32_t jumps = 0;
        walk(nothing, nothing, [&](int32_t t, uint32_t vertex, uint32_t) {
            gpr corner = (gpr)(int32_t)(base + (vertex & 0xFFFFFF));
            float now[9];
            for (int k = 0; k < 9; k++) {
                now[k] = (float)(int16_t)MEM_H((k / 3) * 16 + (k % 3) * 2, corner);
            }
            Sparkle& sparkle = batch->sparkles[t];
            sparkle.jumped = !sparkle.drawn || (sparkle.frame != push_frame - 1) || sparkle_jumped(sparkle.corners, now);
            jumps += sparkle.jumped;
            sparkle.drawn = true;
            sparkle.frame = push_frame;
            std::memcpy(sparkle.corners, now, sizeof(now));
        });
        const size_t first_group = sparkle_group_count;
        part.sparkle_first = (uint16_t)first_group;
        if (snow) {
            // All of it where all jumped (its first frame), in the group the next frame's is paired with.
            const bool all = jumps == triangles;
            const uint32_t id = SNOW_ID_BASE | (number << 1);
            open(id, all);
            walk(put, put, [&](int32_t t, uint32_t, uint32_t indices) {
                if (all || !batch->sparkles[t].jumped) {
                    put(0x05000000 | indices, 0);
                }
            });
            put(pop.values.word0, pop.values.word1);
            if (!all && (jumps > 0)) {
                open(id | 1, true);
                walk(put, nothing, [&](int32_t t, uint32_t vertex, uint32_t) {
                    if (batch->sparkles[t].jumped) {
                        put(VERTICES_THREE, vertex);
                        put(TRIANGLE_FIRST, 0);
                    }
                });
                put(pop.values.word0, pop.values.word1);
            }
        }
        else {
            walk(put, nothing, [&](int32_t t, uint32_t vertex, uint32_t) {
                open(SPARKLE_ID_BASE | (number << SPARKLE_TRIANGLE_BITS) | (uint32_t)t, batch->sparkles[t].jumped);
                put(VERTICES_THREE, vertex);
                put(TRIANGLE_FIRST, 0);
                put(pop.values.word0, pop.values.word1);
            });
        }
        // Loaded again in the part's own group, for what is drawn after the part before another matrix is loaded.
        put(G_MTX_MODELVIEW_LOAD, modelview);
        part.sparkles = (uint16_t)(sparkle_group_count - first_group);
        MEM_W(0, gfx) = (int32_t)(uint32_t)at;
    }
}

extern "C" void mp_model_pop(uint8_t* rdram, gpr gfx) {
    banner_nearer(rdram, part_start, gfx, part_list, part_list_bytes);
    boo_writes_depth(rdram, part_start, MEM_W(0, gfx));
    pupils_blend(rdram, part_start, MEM_W(0, gfx));
    split_sparkles(rdram, gfx);
    part_start = 0;
    // A part drawn through the last course part's load: its own gSPMatrix taken out, and loaded with its ID at the next
    // part's push (load_unloaded), or the part left to RT64 where the game's command isn't that load.
    if (through_matrix != 0) {
        uint32_t word0 = MEM_W(0, through_matrix);
        uint32_t word1 = MEM_W(4, through_matrix);
        if (((word0 >> 24) == G_MTX_COMMAND) && ((word0 & 0x07) == MTX_MODELVIEW_LOAD)) {
            MEM_W(0, through_matrix) = NOOP;
            MEM_W(4, through_matrix) = NOOP;
            if (through_id != 0) {
                if (unloaded_frame != course_load.frame) {
                    unloaded_frame = course_load.frame;
                    unloaded_count = 0;
                }
                if (unloaded_count < UNLOADED) {
                    unloaded[unloaded_count++] =
                        Unloaded{ through_id, through_keep, through_jumped, through_camera, word0, word1 };
                }
            }
        }
        else {
            course_load.valid = false;
        }
        through_matrix = 0;
    }
    if (pushed) {
        GfxCommand command;
        gEXPopMatrixGroup(&command, MODELVIEW);
        mp_display_list::emit(rdram, gfx, &command, 1);
        pushed = false;
    }
    course_load.end = (int32_t)MEM_W(0, gfx);
}

namespace {
    gpr again_tag(uint8_t* rdram, gpr at, int32_t place, gpr mtx, int32_t frame, gpr list, int32_t list_bytes) {
        again_pushed = false;
        course_load.valid = false;
        if ((place < 0) || (place >= QUEUE) || (queued[place] == 0) || (frame != placed_frame)) {
            return at;
        }
        if ((at < list) || (((int32_t)(list + list_bytes - at) - TAG_BYTES) < (list_bytes / 4))) {
            return at;
        }
        float origin[3];
        for (int c = 0; c < 3; c++) {
            origin[c] = element(rdram, mtx, 12 + c);
        }
        for (size_t i = 0; i < placed_count; i++) {
            Placed& p = placed[i];
            if (((p.id & ~COPY_BITS) != queued[place]) || (p.origin[0] != origin[0]) || (p.origin[1] != origin[1]) ||
                (p.origin[2] != origin[2])) {
                continue;
            }
            uint32_t id = p.id | AGAIN_ID;
            if ((p.agains >= AGAINS) || (id == G_EX_ID_AUTO)) {
                return at;
            }
            GfxCommand enable;
            gEXEnable(&enable);
            MEM_W(0, at) = enable.values.word0;
            MEM_W(4, at) = enable.values.word1;
            at += 8;
            p.again[p.agains++] = at;
            const bool kept = drawn_kept(p, camera_of(p.id));
            group(rdram, at, id, kept,
                  (p.wrap_id != 0) ? G_EX_COMPONENT_SKIP : position_of(kept, turning_camera[camera_of(p.id)], p.jumped),
                  (p.wrap_id == 0) && p.spun, (p.wrap_id == 0) ? turning_camera[camera_of(p.id)] : STILL);
            at += 16;
            again_pushed = true;
            return at;
        }
        return at;
    }
}

extern "C" gpr mp_model_again(uint8_t* rdram, gpr at, int32_t place, gpr mtx, int32_t frame, gpr list,
                               int32_t list_bytes) {
    at = again_tag(rdram, at, place, mtx, frame, list, list_bytes);
    again_from = at;
    again_list = list;
    again_list_bytes = list_bytes;
    again_frame = frame;
    return at;
}

extern "C" gpr mp_model_again_pop(uint8_t* rdram, gpr at) {
    at = shadow_tested(rdram, again_from, at, again_list, again_list_bytes, again_frame);
    again_from = 0;
    if (!again_pushed) {
        return at;
    }
    GfxCommand command;
    gEXPopMatrixGroup(&command, MODELVIEW);
    MEM_W(0, at) = command.values.word0;
    MEM_W(4, at) = command.values.word1;
    again_pushed = false;
    return at + 8;
}

// A minigame's own effects, drawn outside the model walk, paired with their own between the game's frames the same way:
// each of its slots (an effect the minigame keeps in a table of its own, a puff or a spark, at its slot's matrix)
// tagged with an ID of the minigame and the slot. Untagged, RT64 paired the draws that look alike nearest first, and
// the number drawn changes from one frame to the next: Mario Party 1's Coin Block Bash, as puffs came and went, drew
// a small puff in the frames between stretched from a big one's matrix across the field. A slot is drawn at its own
// matrix where it wasn't drawn the frame before (the table hands an empty slot to a new effect), or where it moved more
// than the game's `far` from where its step of the frame before goes on to: the table hands a slot on to a new effect
// in the frame its effect ends, too. Coin Block Bash's puffs go at most 50 of its units a frame from where their step
// goes on to, and a slot handed on goes 70 or more (of 2,715 drawn in one play of it).
// - mp_effect_push just before the slot's gSPMatrix, with the list's next command, the slot's key (the game's, as the
//   minigame and the slot: under 2^24), the address of its place (three floats, the game's units), its `far` and the
//   frame's number: the tag at the list's next command, which it returns after itself. The game's table leaves room
//   for it in the list.
// - mp_effect_pop after the slot's display list, with the list's next command: the tag popped, and the command after.

namespace {
    constexpr uint32_t EFFECT_ID_BASE = 0x20000000;
    constexpr uint32_t EFFECT_KEYS = 1u << 24;

    struct Effect {
        int32_t frame = 0;
        float origin[3] = {};
        float step[3] = {};
    };
    std::unordered_map<uint32_t, Effect> effects;
    bool effect_pushed = false;

    float word_float(uint8_t* rdram, gpr at) {
        uint32_t word = (uint32_t)MEM_W(0, at);
        float value;
        memcpy(&value, &word, sizeof(value));
        return value;
    }
}

extern "C" gpr mp_effect_push(uint8_t* rdram, gpr at, uint32_t key, gpr place, float far, int32_t frame) {
    effect_pushed = false;
    course_load.valid = false;
    if (key >= EFFECT_KEYS) {
        return at;
    }
    float origin[3];
    for (int c = 0; c < 3; c++) {
        origin[c] = word_float(rdram, place + c * 4);
    }
    auto found = effects.find(key);
    bool keep = false;
    Effect now;
    now.frame = frame;
    if ((found != effects.end()) && (found->second.frame == frame - 1)) {
        const Effect& before = found->second;
        float off = 0.0f;
        for (int c = 0; c < 3; c++) {
            now.step[c] = origin[c] - before.origin[c];
            float d = now.step[c] - before.step[c];
            off += d * d;
        }
        keep = off <= far * far;
        if (!keep) {
            for (int c = 0; c < 3; c++) {
                now.step[c] = 0.0f;
            }
        }
    }
    for (int c = 0; c < 3; c++) {
        now.origin[c] = origin[c];
    }
    effects[key] = now;

    GfxCommand enable;
    gEXEnable(&enable);
    MEM_W(0, at) = enable.values.word0;
    MEM_W(4, at) = enable.values.word1;
    at += 8;
    group(rdram, at, EFFECT_ID_BASE | key, keep, keep ? G_EX_COMPONENT_AUTO : G_EX_COMPONENT_SKIP);
    at += 16;
    effect_pushed = true;
    return at;
}

extern "C" gpr mp_effect_pop(uint8_t* rdram, gpr at) {
    if (!effect_pushed) {
        return at;
    }
    GfxCommand command;
    gEXPopMatrixGroup(&command, MODELVIEW);
    MEM_W(0, at) = command.values.word0;
    MEM_W(4, at) = command.values.word1;
    effect_pushed = false;
    return at + 8;
}
