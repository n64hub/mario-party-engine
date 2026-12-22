# Rollback for online play: a study

Rollback is not built; only a proof that a frame can be run again is. Online play is lockstep with an input delay
([netplay.md](netplay.md)): each frame waits for every player's pad, so a player's own pad shows late by the delay.
Rollback would run ahead on a guess of the other players' pads and, when a real pad differs, go back to a snapshot and
run the frames again, so the delay is hidden. This note answers whether a recompiled Mario Party can do that, and what
it would take. Measured December 2026.

**In short:** yes, on the desktop, as a large rebuild, and it helps only players about 60 ms round trip or more apart.
In Mario Party 3 on Linux, 214,950 frames run again gave the same game each time, and going back 8 frames took 2 to 3
ms of a 33 ms frame. What is left is work, and three things not tried: Windows, a slower PC, and the other two games.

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
- **Native stacks.** A process's state is partly on the native stack of its thread (`src/process_threads.cpp`), and so
  is the main thread's. A thread parked on a semaphore can't be put back to an earlier stack. In the proof the
  processes are coroutines on stacks of the engine's own at fixed addresses (`src/process_coroutines.cpp`), and the
  main thread's stack is copied where it stands, while the proof runs on one of its own. Each waiting process has only
  1-2 KB in use.
- **Nothing of this copy's own on those stacks.** Mario Party 3's `FlushController` kept how many of this PC's
  controller readings the frame takes in a register across the flush. A re-run came back with its own count, readings
  already used were played again, and a menu took a press nobody made. The desync checker's memory doesn't show it, as
  a register is no RDRAM, so the proof compares the registers too. The count is now a static outside
  `NETPLAY_STATE`.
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

In the proof these are answered from what the first run was answered, so a re-run waits for nothing and sends nothing.
Two of them came up as differences first, and are what a real rollback must also do:

- **A board's tiles.** The main thread sends tiles to be loaded and waits for them within the same frame. A re-run that
  is only given the message "loaded" goes on without the pixels, so they are given back with it.
- **Words other threads write and the main thread reads:** the refresh count, and the graphics frames in flight and
  finished, which decide whether the drawing waits. A re-run needs them as they were after each call.

- **Sound facts can't be guessed.** What the game asks the sound driver (has this ended?) is agreed over the network. A
  guess would be wrong at the end of each sound and cause a rollback there. They would be given at a fixed age that
  every copy has already confirmed.
- **Some places stay lockstep:** an overlay load, a save, and starting or ending an OS thread. The match waits there
  for the real pads.

## Does a re-run give the same game?

In Mario Party 3 on Linux, yes. The proof (`src/netplay/rollback_proof.h` says how it works and how to switch it on)
plays alone. Each frame it goes back N frames, runs them again on the same pads and sound facts, compares every one of
them with its first run, and plays on from the re-run. It compares RDRAM outside the noise with the desync checker's
fingerprint, and the registers of the main thread and of every process.

| Where | Frames played | Not gone back from | Run again | Differed |
| --- | --- | --- | --- | --- |
| Menus, party setup, board openings, instructions | 23,713 | 921 | 98,777 | 0 |
| A turn on Chilly Waters (three times) | 6,421 | 169 | 25,846 | 0 |
| 18 minigames | 19,666 | 150 | 90,327 | 0 |
| **All** | **49,800** | **1,240** | **214,950** | **0** |

Two plays at N = 1, two at 4 and two at 8. Those at 8 first ran the frames on guessed pads (each held as it was) and
then went back once more for the real ones, as a real rollback does: 17,251 guesses, and none left a trace. As a check
on the check, every 60th frame was also run with the A button wrong: 807 times, and all 807 were found to differ.

- **Frames not gone back from** follow one that does what a snapshot doesn't hold: an overlay load, an OS thread's start
  or end, or an answer from a queue the proof doesn't know (loads, saves and the controller port). A minigame had
  one or two such frames, the board turn 13 in 2,063. Each keeps the N frames after it from being gone back over.
- **A wrong guess can run into one of those.** 169 of the guesses asked for something the first run hadn't, and were
  left there. A real rollback would wait at that point for the real pads.
- **What is compared is what the desync checker compares.** The noise is not, as in a match.

What it cost, on the build server with other jobs beside it, in ms:

| | N = 1 | N = 4 | N = 8 |
| --- | --- | --- | --- |
| A snapshot, every frame, mean | 1.7-2.3 | 1.9 | 1.1-1.9 |
| Going back, running again and putting the noise back, mean | 2.2-2.9 | 3.6-4.0 | 2.1-3.2 |
| The same, p99 | 5.7-6.5 | 8.6-8.8 | 4.2-7.3 |
| Of it, one frame run again, mean | 0.4-0.5 | 0.3-0.4 | 0.1-0.2 |

The other jobs moved these more than N did: the N = 4 plays shared the machine with the most. Five of the six plays also
had one or a few steps of 100 ms or more (the longest 281), some of them in the comparing alone, so probably the busy
machine; not looked into. The snapshot copies the 11 MB up to the patches' end whole, not only the written pages.

## In a browser

A page can't copy or switch native stacks without Asyncify over the whole recompiled game, a bigger and slower page
([processes.md](processes.md)). Browser builds would stay lockstep. A rollback copy and a lockstep copy should be able
to play one match, since each still sends its real pads and rollback is a copy's own business; that is not tested.

## The steps, if it is built

1. **A proof, in Mario Party 3 on the desktop, without a network.** Done, on Linux: it holds.
2. **The core** (`src/netplay/session.cpp`): guess pads, go back when a real one differs, wait at the places above.
3. **Mario Party 3:** hold back what the table lists.
4. **Mario Party 2:** the same.
5. **Mario Party:** the same, with its sound facts moved into RDRAM.
6. **The harness:** the lag table and the CI's network runs with rollback on.

**Are the other five worth starting?** Steps 2 and 3 are, if players far apart are to feel less lag: the one thing that
could have ended it, a re-run that differs, didn't happen. Steps 4 to 6 should wait for a Mario Party 3 match that
feels better. Before step 2, the proof should run on Windows, where most desktop players are: its coroutines are
written for Linux on x86-64, a process there ends by throwing an exception on a stack Windows must know of, and the
linker catches the runtime's calls another way. For players under about 60 ms apart none of it changes anything.
