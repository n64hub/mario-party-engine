# WIP, not for merge: Star Lift rings (Refs n64hub/mario-party-3-recomp#330)

Delete this folder before any PR. Nothing in `src/` is changed yet.

## Files
- `ringa.txt`: plan to the Mini-Game Room lift, the reporter's arrival (scene 0x78, yellow star). Recorded seconds
  50-60 at 1280x720, 120 Hz, with `RT64_FRAME_DUMP_RATE=120`.
- `lift.txt`: plan to the departure, the reporter's picture 2 (four characters and a die on the star).
- `room3.txt`: the arrival's route further on.
- `debug-main.patch`: debug switches for `src/model_ids.cpp` at 1e0caa5. `MP_WRAP_MODE` 1 = early return from
  `wrap_tag` (the reporter's test), 2 = no stand-in, 3 = not marked put back; `MP_WRAP_LOG=1` = a line per tagged part
  on stderr; `MP_WRAP_FORCE=all` = a stand-in for every lift part.
- `old.mjs`: `DBG=<debug-main model_ids.cpp> node old.mjs <engine repo> <rev> <out>` writes `model_ids.cpp` at a
  revision with the same switches.
- `sheet.mjs`: a contact sheet out of a dump's frames.bin.

## Measured, arrival only
| model_ids.cpp | stand-ins | rings |
| --- | --- | --- |
| v0.2.73 as published (engine 3f5a66b) | on | yes |
| 3f5a66b in main's build | on | yes |
| 3f5a66b in main's build | early return | yes |
| v0.2.64 as published (engine 1158244) | on | yes |
| 1158244 in main's build | on | yes, one game frame (3 pictures) |
| 1158244 in main's build | early return | none seen, every 3rd picture |
| 1e0caa5 (main) | on | none seen, every 2nd picture |
| 1e0caa5 (main) | forced on every lift part | none seen |

## Second session (handover 2), 2026-12-11 evening
- The reporter's two pictures are the DEPARTURE (`lift.txt`: four characters and the die on the star, a ring
  round them). Their clip is the ARRIVAL (`ringa.txt`, rings in its 3rd and 9th sheet cells, sheet `o/clip3.png` on helga).
  So the arrival is measured (table above), the departure is not: no v0.2.73 departure run exists yet.
- `m0` on helga is main's departure (lift.txt, 1280x720 window, 10 s dump, 994 frames, frame_check passes, no ring
  seen in sheet `o/m0a.png`). Its star is cyan, the reporter's yellow: check the route reaches their lift.
- Next: run v0.2.73 (`17968689046010000-tools/v0273`) on lift.txt the way m0 ran (same seconds, window, rate),
  as the before at their spot; then main's every frame there as the after.
- The first session's commands (remote_frame_dump.sh lines, --seconds) are in its transcript under
  tiss's claude/projects/*star-lift-transition*; *.jsonl (grep "remote_frame_dump").

## Third session (tiss, handover 3), 2026-12-11 ~18:00 Oslo
- How m0 ran (from its folder): lift.txt, `--window 1280x720`, a 10 s dump starting 105.3 s after launch (wall), so
  its `--seconds` was most likely `105-115` (RT64_FRAME_DUMP_SECONDS counts from launch). Frames dump at 640x360.
- Ran both on helga, kept (`rush2049/frame-dumps/c17968689046010000-d73`, `-dmain`), 20 s each:
  ```
  export N64RB=C:/Users/Alek/Documents/Source/N64Recomp-browser; source ~/.claude/helga-queue.sh
  R=rush2049/mp3-star-lift-17968689046010000/repo/roms/marioparty3.us.z64
  bash "$OPS_TOOLS/remote_frame_dump.sh" rush2049/17968689046010000-tools/v0273/MarioParty3Recompiled-v0.2.73-linux-x64 \
    MarioParty3Recompiled marioparty3.n64.us.1.0 $R lift.txt d73 --window 1280x720 --rate 120 --seconds 95-115 --keep
  (same with rush2049/mp3-star-lift-17968689046010000/game-main and dmain)
  ```
  Results: d73 1686 frames, dmain 1687, both 84 presented/s but only 1.2-1.4 of the game's own a second: the game
  barely moved in 95-115, so the span probably MISSED the lift (m0's had 19.3/s). Not yet looked at. First list the
  frames (`bash hs.sh d73 list`) and a sheet; if it's a still screen, compare plan.log wall times with m0's and move
  `--seconds`.
- `hs.sh <dump> <sheet.mjs args>`: runs sheet.mjs on helga in the frame-dump image (no node on helga itself).
- Kept dumps go 6 h after last use (FRAME_DUMP_KEEP_HOURS), m0 included (made 12:39 CET).

## Fourth session, 2026-12-11: done, no engine change needed
- The table above is wrong in one line: 1158244 with the early return shows the same one-frame ring (frames 436-437),
  missed by looking at every 3rd picture. The stand-ins never made a ring.
- v0.2.64's ring: a wall section past the eye drawn at its new place. f4bac69 addresses it (matched from the
  log and its commit message, not from a run of that commit alone).
- v0.2.73's rings: sections that took a new model ID and lost their pair. Fixed in 0d9d934, in v0.2.75 (412747b).
- Rings counted by angle in every in-between frame: departure 17 in v0.2.73, 0 in v0.2.75 and main; arrival with
  3f5a66b's model_ids.cpp 32, with the early return 33, v0.2.75 0. main's
  arrival (g0) has two lone hits past the opening, frames 128 (0.44, the threshold) and 594 (0.50), not looked at
  before the recording was deleted: not shown to be rings, nor ruled out.
- #330 answered and closed.
