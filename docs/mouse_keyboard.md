# Mouse and keyboard

What playing the three games with a mouse and keyboard would take, so that each minigame can be played with them and
feels right (a cursor that follows the mouse in Face Lift, a drag back and let go to cast in Cast Aways, WASD to walk),
and where the games stand today. Nothing of this is built yet: this page is the study it starts from.

## Where the games stand

All three games read their input through RecompFrontend's `recompinput`, the same in each, and none of it is the
games' or this repo's code. Each game's `src/main/main.cpp` hands ultramodern `recompinput::poll_inputs` and
`recompinput::profiles::get_n64_input`; the game's `osContGetReadData` (ultramodern's `input.cpp`) asks the latter
for each port's N64 pad, which ORs the buttons and adds up the stick of the controller's and the keyboard's profiles.
`patches/pad.c` here only fixes a race at boot.

**The keyboard plays everything already, as a pad.** Its default mapping (`recompinput/src/input_mapping.cpp`),
which no game changes, and which a player can rebind on the Controls tab:

| N64           | Key                  |
|---------------|----------------------|
| Stick         | W A S D              |
| A, B          | Space, Left Shift    |
| Z, L, R       | Q, E, R              |
| Start         | Enter                |
| C buttons     | arrow keys           |
| D-pad         | I J K L              |

The stick from keys is full tilt in eight directions only, so a minigame that wants part of a tilt, a smooth turn of
the stick or a point on the screen is played poorly, or hardly at all, from the keyboard.

**The mouse doesn't reach the games.** RecompFrontend collects its motion and wheel (`input_events.cpp`) and scales
the motion by the Mouse Sensitivity setting (`get_mouse_deltas`), but nothing calls it, and a mouse button or motion
can't be bound to an N64 input (`InputType::Mouse` reads as 0, marked as a TODO, in `input_state.cpp`). The settings
menu (RmlUi) does take the mouse.

All three games set `has_mouse_sensitivity` in their `config.cpp`, so their General tab shows Mouse Sensitivity, the
option Zelda's recomp aims with. Here it does nothing, but above 0 it locks the cursor in relative mode during play
(`input_events.cpp`). It should go, or become the setting of the relative schemes below.

There is no way yet for a game's patch to ask the host for input of its own: no native in any game's `syms.ld` reads
the mouse or the keys. Adding one is the usual way of a native (a name in the game's `patches/syms.ld`, its function
in `src/game/recomp_api.cpp`, or in this repo's `src/` for all three).

In a browser, N64Recomp-browser's patch of RecompFrontend drops mouse motion while relative mode is on and the page
hasn't locked the pointer, and its shell asks for unadjusted movement when it locks. An absolute position (the mouse
over the canvas) needs no lock.

## What it would take

### 1. The mouse to the game, once for all three

A native here that gives a game's patch the mouse's place in the game's own screen coordinates (320×240, through the
window's aspect as `src/aspect_ratio.cpp` and the HUD place the picture), its buttons and its wheel. On top of it, a
few ways of turning the mouse into what a minigame expects, each written once:

- **Absolute cursor:** the minigame's own cursor, hand or pen is put where the mouse is (Face Lift, Crazy Cutter).
  A minigame's patch writes the mouse's place into the minigame's own variable, which has to be found per minigame.
- **Drag:** while a button is held, the stick follows the mouse's drag from where the press began, and goes back to
  the middle as the button is let go (Cast Aways' cast).
- **Circle:** the stick points from the screen's middle to the mouse, so circling the mouse turns the stick (Tug o'
  War, Pedal Power, Paddle Battle, Cast Aways' reel).
- **Aim:** the stick points from the player's character to the mouse (Bowl Over's shell).

Each minigame names its way in a table keyed by the game and its overlay, so the combined program's minigames from
each game take theirs with them. The device used last wins: the cursor hides as a pad or a key is pressed, and the
mouse takes over as it moves.

A mouse-only fallback where nothing more is written, the menus included: left click is A, right click B, the wheel
the D-pad's up and down.

### 2. The list of minigames that need it

Of the about 186 minigames (Mario Party 50, Mario Party 2 65, Mario Party 3 71), most are walk and press, which WASD
and Space already play. The ones a mouse changes, from Super Mario Wiki's pages so far:

| Minigame              | Games      | Controls                                      | Way     |
|-----------------------|------------|-----------------------------------------------|---------|
| Face Lift             | MP1, MP2   | a hand; hold A to grab and pull Bowser's face | cursor  |
| Crazy Cutter(s)       | MP1, MP2   | the stick steers the cutter along the line    | cursor  |
| Cast Aways            | MP1        | flick the stick to cast, rotate it to reel    | drag, circle |
| Bowl Over (solo side) | MP1, MP2   | the stick aims the shell, A throws            | aim     |

The wiki's lists say nothing of controls, so only these were read. Tug o' War, Pedal Power and Paddle Battle (MP1)
are likely circles, and Mario Party 3's Hand, Line and Sinker, Etch 'n' Catch, Tidal Toss and Popgun Pick-Off
likely a reel, a cursor and aims, unread. An estimate: 25 to 35 minigames in all. The exact list should be read from
the games themselves, each minigame's rules screen or its code (the Mario Party 3 decompilation names each
minigame's overlay, `ovl_01_hand_line_sinker` on), not the wiki.

### 3. Each minigame

A drag or circle minigame is an entry in the table. A cursor or an aim needs the minigame's own variable found (its
cursor's place, its character's place on the screen) and a patch that writes it, and each needs playing with the
mouse until it feels right. Some minigames' rules screens and prompts show N64 buttons; for a keyboard or mouse player
they could show the key or the gesture where that device was used last, which is a set of pictures per game.

### 4. The menus

The games' menus are lists moved by the stick or the D-pad. Pointing at an item needs each screen's item boxes and
its selection found: title, file select, mode select, character and board setup, the board's dice, items, shops and
junctions, the minigame rooms and the pause menu, about 15 to 20 screens in each game. Until then the fallback in 1
plays them.

### Two players on one keyboard

The keyboard is one profile, one player. Two on one keyboard (WASD and the arrows, say) would be a change in
RecompFrontend, and the arrows are the C buttons today.

## How much work, and the value

| Piece                                  | Size, in units of work |
|----------------------------------------|------------------------|
| 1. Mouse to the game, its ways         | 2 to 3                 |
| 2. The exact list                      | 1                      |
| 3. Each minigame                       | 12 to 20               |
| 4. Pointing in the menus               | 15 to 25 (three games) |

A drag or circle entry is a fraction of a unit; a cursor or aim minigame about one.

The value is highest in the cursor and circle minigames, which keys play badly (Face Lift and Crazy Cutter all but
not), and Mario Party's stick-turning minigames, the ones known for the blisters they gave. Next are players without a
pad, most of all on the games' pages in a browser. It is lowest in a party: the mouse and keyboard are one player, so
four people still need pads. The walk-and-press minigames gain nothing over the keyboard as it is.

The order that gets the most for the least: 1, then 2, then the cursor, circle and drag minigames, then the rest by
how much the mouse changes them; pointing in the menus last, and only where a menu is played most.
