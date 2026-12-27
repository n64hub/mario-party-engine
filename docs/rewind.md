# Rewind and save states

With Rewind and Save States on (General tab, off by default), a player can hold Rewind to go back through the last
minutes, keep one moment with Save State and return to it with Load State. The Windows and Linux builds have it, not the
pages: it needs the game's threads on stacks that can be copied, which a browser doesn't offer.

| Action     | Controller           | Keyboard  |
|------------|----------------------|-----------|
| Rewind     | Left stick, pressed  | Backspace |
| Save State | none                 | F5        |
| Load State | none                 | F7        |

- The option takes effect the next time the game starts, since it decides what the game's threads are made of. With it
  off nothing here runs, and the game's threads and processes are the native ones they always were.
- What is kept lives in memory: it is gone when the game closes, and there is one saved state, not a list.
- Rewind goes back a few minutes: up to 256 MB of changes are kept, the oldest dropped first.
- The game's own save goes back with it. A game rewound to before it saved has its save file as it was then.
- Online play has none of it.

## How it works

A copy of a running game is its RDRAM and everything the program holds of it outside RDRAM: what its threads were in the
middle of, messages on their way, the video interface, the loaded overlays, the save. The threads are the hard part. A
host thread that waits in the middle of a function can't be put back to an earlier wait, and a game has a thread for each
of its OS threads and each of Hudson's processes ([processes.md](processes.md)).

So with the option on they are all coroutines on one host thread, each on a stack at a fixed address (N64ModernRuntime's
`ultramodern/coroutines.hpp`). A waiting coroutine is the used bytes of its stack and its registers, plain bytes that can
be copied and put back in place. `recomp::game_state` (`librecomp/game_state.hpp`) copies the runtime's part,
`src/process_rewind.cpp` runs the processes on such coroutines, and `src/rewind.cpp` keeps the copies.

- **When.** `mp_rewind::frame` is called once a game frame from `mp_netplay_flush`, on the game's main thread with no
  process running and the frame's display list submitted. It waits for the RSP task in hand, which writes RDRAM.
- **What is kept.** A copy every 4 game frames. The newest is whole, and each one before it is only the 64-byte pieces of
  RDRAM the next one changed, as they were: 40 to 220 KB each in Mario Party 3. Going back undoes them one by one.
- **Going back.** The copy is put back and the game runs its next frame, which draws the picture. Held for a quarter of a
  second, so that a stick clicked by chance does nothing, Rewind goes back
  a copy each frame, two after 3 seconds and four after 6, with the sound silent.
- **Mods.** A mod's memory is in RDRAM too, and goes back with the game. What a mod keeps elsewhere, a native library's
  own variables or an interface it draws with `recompui`, doesn't.

## State outside RDRAM

What the engine or a game keeps of a scene in C++ (how wide its picture is drawn, which sprites go to the window's sides)
must go back too, or a rewind into another scene draws it with the wrong one's. A file with such state names it once,
after its definitions, with `src/rewind_keep.h`:

```cpp
mp_rewind::Keep keep(picture_widest, picture_sides, zooms);
```

State that is set and read within a frame needn't be: a rewind lands between frames.

Code called by the game must not hold anything with a destructor on the stack across a call that can switch threads or
processes. A coroutine that is dropped or put back isn't unwound.

## In a game

- `CMakeLists.txt` sets `RECOMPINPUT_REWIND` ON before RecompFrontend, `if (NOT EMSCRIPTEN)`, which gives the Controls tab
  the three actions, and compiles `src/process_rewind.cpp` and `src/rewind.cpp`. Without it both are nothing and needn't
  be compiled.
- `src/game/config.cpp` calls `mp_rewind::add` for the option, after Fast-Forward's.
- `src/main/main.cpp` calls `mp_rewind::init` after the config is loaded, and queues silence while
  `mp_rewind::rewinding()`.

## Testing it

- `MP_REWIND=1` turns it on for this run whatever the option says.
- `MP_REWIND_TEST=<seconds>:<seed>[:<start>]` with it goes back by itself every so many seconds, from the first Save
  State on and never past it: a random way, at one jump or held. Less far than was played since the last time, mostly,
  so the game still gets on. It prints each jump, and every 5 seconds what the copies cost. Save where the same
  buttons lead on from any later moment: a jump back over a choice in a menu is played on without that choice. With
  `<start>` it needs no Save State, and goes back from so many seconds after the program's start, however far.
- `MP_REWIND_FRAMES=<n>` copies every n game frames rather than 4.
- `MP_REWIND_CHECK=1` compares all of the game's memory with each copy, and stops the program at a write the copy missed: one
  the next copy is not told of either. (The renderer may write a frame it drew just after a copy.)
  Slow: not for judging how smoothly a game runs.

A play with random input and these on is the test of a change here: a stale thread, pointer or message shows as a crash
or a picture that stands still.
