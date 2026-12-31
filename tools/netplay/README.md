# Netplay test tools

Most of these come from drwienerful's netplay for Mario Party 3 (its tools folder), Copyright (C) 2026
drwienerful, GPL-3.0-or-later. They are ported to the engine's netplay core (src/netplay): its MPNET_* settings,
its log lines, its recordings and its dumps. Each file says what came from him and what was changed. Run them with
`python -I`. Each prints its usage when run without arguments.

**np_test.py** starts one copy of a game per seat on this computer, joins them in one match, lets them play for
some seconds, then says whether they stayed the same: the log lines, the recordings compared, the saves checked,
and the first difference taken apart by rdiff.py. `python -I np_test.py 200 --exe PATH\TO\Game.exe --seats 2`. With `--profile bad` the copies play
over relay.py, with `--pads SEAT:SOURCE` a seat is an emulated player, and the report gives the lag. With
`--crash 1:5000` seat 1's game ends at frame 5000 as in a crash and is opened again, to come back into the match.

**emu.py** (written for the engine) runs emulated players with no game: 2 to 4 `netplay_emu` copies of the core over
the network emulator, judged on sync and lag; engine CI runs its `ci` suite. `python -I emu.py --emu build/netplay --suite ci`

**relay.py** (written for the engine) is the network emulator: delay, jitter, loss, duplicates, reordering, a player
dropping out, a player behind a router. `python -I relay.py --link host=7101:127.0.0.1:7100 --profile bad`

**lag.py** (written for the engine) turns the copies' `MPNET_LAG` logs into the lag numbers (docs/netplay.md).
`python -I lag.py seat0/lag.txt seat1/lag.txt`

**np_record.py** prints and compares the recordings MPNET_RECORD writes (the inputs and the fingerprint of every
frame). `python -I np_record.py compare seat0.rec seat1.rec`

**digest_cmp.py** compares the fingerprints in two recordings frame by frame and shows where they first part.
`python -I digest_cmp.py seat0.rec seat1.rec --detail 5`

**rdiff.py** compares two RDRAM dumps (MPNET_DUMP_AT, MPNET_SNAPS) and names the changed areas: noise list, symbols,
heaps and frame buffers. `python -I rdiff.py autopsy-f1200-seat0.bin autopsy-f1200-seat1.bin --game-id mp3`

**two_pc.py** plays a match between this Windows PC and a Linux one over the network between them, joined with a room
code through the online screen (**pc_seat.py** and **pc_seat.sh** are one player), and compares what the two recorded.
Give one player a script that starts a party (`--pads-host script:FILE`): random pads never press Start, so without one
the match only loops the title, which it refuses unless you say `--title-only`. The report's `scenes` show what the
game went through; read them before you call a run play. With `--remote-zip` the Linux PC plays the release's Linux
program, so the match is Windows against Linux.

**same_game_code.sh** tells whether a release's archives can play together: it reads each program's game code
(`docs/netplay.md`, The game check at connect). `bash same_game_code.sh GAME-windows-x64.zip GAME-linux-x64.tar.gz`

**np_video.py** records the windows of running games (found by their program) to a video with ffmpeg; np_test.py
uses its screenshot code. `python -I np_video.py out.mp4 60 --exes PATH\TO\Game.exe`

**memwatch.py** watches Mario Party 3's party start in a running game's memory, to see what changes and when.
`python -I memwatch.py --exe PATH\TO\Game.exe`

**mp2/probe_run.py** runs np_test.py for Mario Party 1 or 2 with that game's names. `python -I mp2/probe_run.py 2
600 --game-dir DIR`

**mp2/drive.py** starts, screenshots and stops one test copy of Mario Party 1 or 2, to play by hand.
`python -I mp2/drive.py start --game-dir DIR`

**mp2/rdiff.py** is rdiff.py with Mario Party 2's heaps (or 1's with RDIFF_GAME=1). `python -I mp2/rdiff.py A.bin
B.bin`

**mp2/splits.sh** prints a run's first differences and the repairs that touched game memory. `sh mp2/splits.sh
RUN_DIR [N]`

**mp2/callers.py, addrmap.py, findtwin.py, dis.py, insdiff.py** read a ROM and its symbol file: who calls a
function, which address in one build is which in another, a function's twin, its MIPS code, and how two builds'
code differs. dis.py and insdiff.py need rabbitizer (`pip install rabbitizer`). `python -I mp2/callers.py ...`
(each prints its arguments).
