# Rollback for online play: a study

Nothing here is built. Online play is lockstep with an input delay ([netplay.md](netplay.md)): each frame waits for
every player's pad, so a player's own pad shows late by the delay. Rollback would run ahead on a guess of the other
players' pads and, when a real pad differs, go back to a snapshot and run the frames again, so the delay is hidden.
This note answers whether a recompiled Mario Party can do that, and what it would take. Measured December 2026.

**In short:** probably, on the desktop, as a large rebuild, and it helps only players about 60 ms round trip or more
apart. Time per frame is not the obstacle; the game's state on native thread stacks is. No frame has been re-run yet,
so that a re-run gives the same game is not proven.

## The lag there is to hide

`tools/netplay/emu.py --fps 30`, 2 players, on the build server. The games run at 30 frames a second in the menus and
minigames measured below; netplay.md's lag table is at 60.

| Network | Delay (frames) | Input to screen p50 / p95 ms | Rollback could hide, p50 ms |
| --- | --- | --- | --- |
| lan | 1 | 34 / 37 | 0 |
| rtt30 | 1 | 34 / 39 | 0 |
| rtt60 | 1-2 | 67 / 74 | 33 |
| rtt120 | 2-4 | 101 / 140 | 66 |
| rtt200 | 4-6 | 134 / 213 | 100 |
| jitter20 | 2-3 | 67 / 112 | 33 |
| jitter50 | 3-4 | 101 / 157 | 67 |
| bad | 4-6 | 201 / 205 | 166 |

The last column is an estimate: it keeps one frame of delay (34 ms), which a near match has anyway. The price is that
the other players' characters jump when a guess was wrong.

## What a snapshot and a re-run cost

The released Linux builds on the build server (Ryzen 9 9950X3D, other jobs beside them), four computer players, menus
and three to five minigames each, 160 s or more a game. All three ran at 30 frames a second. A slower PC takes longer
and has not been measured.

| | Mario Party | Mario Party 2 | Mario Party 3 |
| --- | --- | --- | --- |
| Processes and the game's main thread, CPU ms a frame | 0.2-1.1 | 0.2-0.8 | 0.2-1.1 |
| Most process threads alive | 17 | 24 | 47 |
| RDRAM written in two frames, highest p50 (4 KB pages) | 157 | 168 | 154 |
| RDRAM written in two frames, most (4 KB pages) | 305 | 309 | 205 |

Copying the whole 8 MB takes 0.6 ms (0.9 with cold caches; p95 1.3) to save and 0.4 ms (0.8; p95 1.3) to put back.
Going back 4-8 frames is then about 10 ms of a 33 ms frame at most, and copying only the written pages (0.6 MB or so) would
make the snapshot smaller still. The audio tasks (0.1-0.7 ms a frame) are not in this: they are not run again.

## What a snapshot must hold

The snapshot point is `mp_netplay_flush` (`src/netplay/engine_native.cpp`), once a game frame: every process has handed
the baton back and the main thread is always at the same place.

- **RDRAM outside the game's noise ranges.** Those ranges (each game's `src/game/netplay.cpp`) are what may differ
  between two copies: the sound driver and its heap, the scheduler, frame buffers, display lists. They run on in real
  time, so they are not put back. The desync checker's repair already writes RDRAM this way.
- **The patches' own state**, past the first 8 MB (`NETPLAY_STATE`; `PATCH_STATE` in Mario Party 2).
- **Native stacks, the obstacle.** A process's state is partly on the native stack of its thread
  (`src/process_threads.cpp`), and so is the main thread's. A thread parked on a semaphore can't be put back to an
  earlier stack. Both would have to become coroutines on stacks of the engine's own at fixed addresses, so that the
  stack and registers are copied with the rest. Each waiting process has only 1-2 KB in use. Two things to watch: a
  process ends by throwing out of the recompiled code, and `recomp_context` holds a pointer into itself (`f_odd`).
- **State the host keeps.** librecomp's table of loaded overlays; and in Mario Party the sound facts
  (`src/game/frame_facts.cpp`: commands, facts, voices), which would move to `NETPLAY_STATE` as in Mario Party 2 and 3.

## What a re-run must hold back

| | Mario Party | Mario Party 2 | Mario Party 3 |
| --- | --- | --- | --- |
| Graphics tasks: the lists are built, only the last frame's is sent; a waiter still gets its answer | yes | yes | yes |
| Waits for the screen's refresh | yes | yes | yes |
| Sound effects and songs, started and stopped | yes | yes | yes |
| Rumble, controller reads, save writes | yes | yes | yes |
| Board picture tiles, loaded by threads of their own | yes | yes, and the game waits for all of them | yes |
| Sound state outside RDRAM | yes | no | no |

- **Sound facts can't be guessed.** What the game asks the sound driver (has this ended?) is agreed over the network. A
  guess would be wrong at the end of each sound and cause a rollback there. They would be given at a fixed age that
  every copy has already confirmed.
- **Some places stay lockstep:** an overlay load, a save, and starting or ending an OS thread. The match waits there
  for the real pads.

## Would a re-run give the same game?

The desync checker compares the copies' RDRAM each frame, outside the noise ranges, and copies given the same pads and
facts stay equal. That suggests a re-run would match too, but doesn't prove it: ultramodern takes messages from host
threads whenever the game next sends or receives one, so their order within a frame can change.

## In a browser

A page can't copy or switch native stacks without Asyncify over the whole recompiled game, a bigger and slower page
([processes.md](processes.md)). Browser builds would stay lockstep. A rollback copy and a lockstep copy should be able
to play one match, since each still sends its real pads and rollback is a copy's own business; that is not tested.

## The steps, if it is built

1. **A proof, in Mario Party 3 on the desktop, without a network:** processes and the main thread on coroutines, then
   each frame go back N frames, run them again and compare RDRAM. If this doesn't hold, the rest is not worth starting.
2. **The core** (`src/netplay/session.cpp`): guess pads, go back when a real one differs, wait at the places above.
3. **Mario Party 3:** hold back what the table lists.
4. **Mario Party 2:** the same.
5. **Mario Party:** the same, with its sound facts moved into RDRAM.
6. **The harness:** the lag table and the CI's network runs with rollback on.
