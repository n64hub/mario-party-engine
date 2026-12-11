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
