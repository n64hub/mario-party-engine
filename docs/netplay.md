# Online play

## Joining without port forwarding

Two players behind home routers reach each other with a hole punch (`src/netplay/punch.h`, `stun.h`, `udp.h`), written
from scratch for this engine from the standard technique: RFC 5389 (STUN) for each side's public address, RFC 8445's
connectivity checks for the punch itself. No other project's punch code was read or copied.

1. **Gather.** Each player opens one UDP socket and asks STUN servers which public address and port it leaves its
   router from. Two servers' answers tell whether the router keeps one port for every destination (most home routers:
   the punch works) or gives each destination its own (a symmetric NAT: it cannot). The socket's LAN address is added,
   for two players in the same home.
2. **Swap.** The two exchange one line each, `mpp1 <nonce> <nat> <address:port>...`, through the room's mailbox. The
   nonce is random per attempt; a probe carrying both sides' nonces is the only thing the punch takes as the peer's.
3. **Punch.** Both send 22-byte probes (starting `MPHP`) to every address of the other's every 50 ms. A probe out
   through a router opens it for answers from that address, so once both have sent, probes get through both ways. A
   side is done when the other says it heard it; the socket is then connected to the address the peer's probes came
   from and handed to the netplay core. The core passes each datagram to `punch_answer_late()` first, which answers a
   probe from a peer still punching and tells the core to drop it.
4. **When it fails** (a symmetric NAT, no STUN answer, or nothing through in 10 s), `PunchResult::why` is a sentence for
   the lobby, saying why and that joining falls back to address and port (the host's port forwarded, or opened by
   UPnP).

### Outside services it talks to

| Service | What for | What it sees |
| --- | --- | --- |
| `stun.l.google.com:19302`, `stun1.l.google.com:19302` (Google) | the public address (gather, step 1) | the player's public IP address and port; a 20-byte request with no other data |
| `stun.cloudflare.com:3478` (Cloudflare) | the same, when a Google server does not answer | the same |
| `ntfy.sh` | the room's mailbox (the swap, step 2) | the room's messages, encrypted, and the player's IP address |

Only the first two STUN servers that answer are asked. Nothing else leaves the PC before the players are connected.

### Testing it

`tools/netplay/test_punch.sh` runs players behind emulated home routers: real Linux NAT (iptables MASQUERADE and
conntrack) in network namespaces, with two STUN servers (`tools/netplay/stun_server.py`) on an emulated internet and
`tools/netplay/punch_cli` as each player, a file standing in for the mailbox. It checks that a router takes nothing in
unasked, that the punch gets through two port-keeping routers and carries 100 datagrams each way after, that two players
behind one router find each other by LAN address, and that a symmetric router fails with the lobby's sentence naming
it. It needs root where network namespaces work (a container with `--cap-add NET_ADMIN --cap-add SYS_ADMIN`):

```sh
sudo tools/netplay/test_punch.sh      # from the engine's root
```

`punch_cli selftest` checks the STUN parsing against RFC 5769's sample response, the candidate line, and malformed
input, with no network.

## The core: lockstep, the desync checker, repair and restart

`src/netplay/` (`netplay.h`, `session.cpp`, `digest.*`, `game_set.*`, `sha256.*`, `udp.*`, and `pads.*` for the
harness's emulated pads) is the engine's netplay core. A game whose build lists the engine's sources one by one lists
`src/netplay/pads.cpp` with the others. It is drwienerful's netplay for Mario Party 3 (`native/mp3_netplay`, GPL-3.0), written again as engine C++ for
Windows and Linux and for every game the engine runs. The design, the facts bits, the noise list, repair, the dead-stack
zeroing and the test tools are his; the credit lines in each file say which part came from where.

### How a match runs

- **A star through the host.** Seat 0 hosts; every other copy (up to 4) talks only to it. At game frame `t` a copy
  sends its local pads and facts for frame `t + delay`. The host makes agreed frame `f` once every seat has sent it:
  each game port takes the pads of the seat and controller `MPNET_PORTS` maps to it (a port no one has reads as "no
  controller"), and the facts are OR'd. Every copy then plays the same agreed frame. The first `delay` frames have no
  pads.
- **Never a timer between a pad and the wire.** A pad goes out the moment the game's flush makes it. Every packet
  carries every frame the other side has not confirmed yet (as many as fit in 1400 bytes), so a lost packet costs
  nothing the next one does not carry; resends go every 10 ms while something is unconfirmed. A copy waiting for a late
  frame waits in 2 ms steps.
- **The input delay** is `MPNET_DELAY` frames, or, at 0, set from ping: the 90th percentile of 25 round trips at
  connect, `clamp(((ms + 15) * 3 + 99) / 100, 2, 20)`. It lives in one place in the session (`State::delay`, used by
  `frame()`, the start frames and `reset_lockstep()`), so changing it at an agreed frame later is a local change.
- **Packets** are UDP, at most 1400 bytes, each with a header: `u32 'MPNP'`, `u8` version (1), `u8` type, `u8` seat,
  `u8` 0, `u64` the match's key (`MPNET_KEY`), `u32` the match's generation (one more after each restart). A packet
  with another key or generation is dropped. The host takes a seat's address from its latest valid packet, and a guest
  the host's, so a router or relay that moves a port mid-match does not end it. Large things (the game check, the
  start, a restart) go as blobs in 1024-byte chunks, eight in flight.
- **Giving up.** With nothing from a peer for 60 s (three times that while connecting and in the first 60 frames,
  `MPNET_GIVE_UP` to change it) the match ends; so does a `BYE` when a player leaves. The game plays on alone.

### The game check at connect

Each copy describes itself as a list of items (`game_set.h`): the program (its version and the SHA-256 of the
executable), the ROM's SHA-256, every enabled mod in load order (its id, version and the SHA-256 of its file), the
settings two copies must share to stay in step, and the play options. A guest whose program, ROM, mods or settings
differ from the host's is refused, and both sides are told what differs, one line each ("Player 2 has a different ROM
from the host's", "Player 2 lacks the mod ..."). Play options are never a reason to refuse: the host's apply for the
match (Board Movement, Map Scrolling, Character Models, Input Lag, whatever the game lists).

### Saves over the network

The host sends its save with the start. Every copy, the host too, then plays the match on `saves/<game id>/online.bin`,
a copy of the host's save, so no one's own save is touched and every copy starts from the same one. The connect, and so
the save, has to happen before the game reads its save; each game places that.

### Window shapes in a match

Players keep their own window shapes: a 4:3 player, a 16:9 one and a 21:9 one can play one match, each picture filling
its own window. A game's widescreen patches read the window's shape for two different things, and a match keeps them
apart:

- **Play**: what stays in the game's memory. That covers a camera's clamp on a board's map, a stage's model made wider,
  a model hidden or loaded past 4:3, an item or a player placed out at the window's side, and the tiles a background
  reserves. These read `mp_play_aspect_ratio()` (src/netplay/engine_native.cpp). In a match it returns the one shape
  every copy agreed at connect. Out of a match it returns the window's own, as `mp_aspect_ratio()` does.
- **Picture**: what only draws. That covers a scissor, a viewport, a projection, a command in a display list, and
  the HUD's and wipes' places. These read `mp_aspect_ratio()` (src/aspect_ratio.cpp), the window's own, in a match too.

The play aspect is the widest in the room. Each guest's JOIN carries its picture's shape (`Game::window_aspect`,
`mp_display_list::picture_aspect()`: the window's, or 4:3 with Aspect Ratio Original). The host takes the widest of
its own and theirs, and sends it in the start. It goes as the float's bits, so every copy plays by the same float. It
stays for the whole match, restarts included, and a recording keeps it. A shape outside 4:3 to 4:1 reads as none (0).
`Session::play_aspect()` gives it; 0 means not in a match.

The cost of taking the widest is that a narrower player's window shows less than the game was placed for. The board
camera stops short of the map's sides by the widest window's margin, and a 4:3 player sees the map's edge spaces at the
window's edge. Players or items placed out to a 21:9 window's sides are cut off in a 4:3 one. A stage made wider shows
stretched. The game stays the same on every copy, and that is what a match needs. A game may still keep a reader on the
picture when it changes only what is drawn.

An engine patch must not call a new native (Hooking a game in, below), so `mp_play_aspect_ratio` is the game's to
list in its `syms.ld` and call. An engine helper whose result stays in memory takes the aspect from its caller:
`board_back_stage_widened_at(widest, aspect)`. `board_back_stage_widened(widest)` stays as it was, on the window's
shape, so a game that doesn't play online builds unchanged.

**The engine's readers** (src/, patches/):

| Reader | Kind | Why |
| --- | --- | --- |
| `board_back_stage_widened_at` (patches/board_back.c) | play | Its result is a stage model's scale in x, kept in the game's heap. The caller passes the play aspect. |
| `board_back_stage_widened` (patches/board_back.c) | window | The same on the window's shape (`mp_aspect_ratio`): for a game out of online play only. |
| `picture_x` (patches/board_back.c) | picture | x of a G_EX command in the background's own list. |
| camera_view.c `split_times`, `split_edge`, `split_centre_x`, `split_picture`, the viewport | picture | Scissors, viewports and projections of a split screen's pieces, written to the frame's list and to the patch's own draw buffers (`centred_viewports`, `shifted_projections`). |
| src/hud.cpp (the sides' zoom, `picture_short_half`, `zoom_to_sides`, the front pictures) and src/wipe.cpp | picture | The HUD's and the wipes' commands in the frame's display list, rewritten on the way to RT64. |
| `mp_aspect_ratio`, `mp_picture_widening` (src/aspect_ratio.cpp) | picture | The window's own, for a game's draw-only readers. |

**A board's tiles.** A wider window does not make the tile picker reserve more tiles: `board_back_area` always picks
under a 21:9 picture (the game's `WIDE_SIDE`, 120 pixels past each side of 320), and the extra slots
(`board_back_archive`) are the same at every shape. Two things still made the tiles picked, and so the order the
game's heap takes them in, follow the window:

- the board camera's clamp, which is the game's play reader (below);
- the last frame's view, which `board_back_area` adds to this one's while the map pans. It took the view the game's
  patch passed to `board_back_view`, and Mario Party 2 and 3 zoom that view by the window for a map no wider than
  320 (and by the 2D Backgrounds setting). `board_back_area` now keeps its own history of the views the game picked
  tiles for, so the picture's zoom no longer reaches the heap.

`board_back_4x3()` follows the view passed to `board_back_view` too, so a play write gated on it follows the window
wherever the game zooms that view by the window's shape. Mario Party 2 has five such gates; Mario Party's Mini-Game
Island HUD is one.

**Memory that only draws** differs between copies with different windows, and stays out of the checker through each
game's noise list:

- the frame's display lists and `gMainGfxPos`, which hud.cpp's `mp_hud_list_picture_start`/`end` and camera_view.c
  write into, as do Mario Party 3's display-list rewriters in src/game/recomp_api.cpp (the snowball sea, the pump
  flash, whose list is kept at 0x80107738, the popgun house, the fowl sky);
- the game's camera viewports per frame in flight (Mario Party 2's Camera + 0x58), which `vscale`/`vtrans` zoom, and
  Mario Party's Face Lift camera `vtrans`;
- the projection matrices `camera_view_projection` writes, if a game keeps them in its camera;
- Mario Party 3's Game Guy's Magic Boxes mask buffers and Mario's Puzzle Party cloud sprite x, and Mario Party 2's
  Dungeon Dash haze sprite and the clear colour;
- the scheduler's swap-chain message ring and `D_800BD810` (Mario Party 3's names), which follow when RT64 presents.

The ranges and their names are each game's. They go in its noise list with these reasons, on its online card.

**The games' readers** are marked play or picture on each game's online card. A game changes only its play readers
to `mp_play_aspect_ratio`:

- **Mario Party** already keeps them apart (patches/determinism.c `play_aspect_ratio()`, 23 play readers). It only
  has to return the native. Three are still on the window: `widen_object`/`widen_model` (widescreen.c), which take
  `board_back_stage_widened_at(widest, play_aspect_ratio())`; the results screen's row slide (us.toml); and the
  instructions' cloud step (src/game/instructions.cpp, `mp_picture_widening`).
- **Mario Party 2**: 19 play readers, among them the board camera's clamp (background.c), Crazy Cutters' layout, the
  stage widenings, the parade, Blooper and Honeycomb places, the Cake Factory items and the Bowser Space text box. Its
  five `board_back_stage_widened` calls (widescreen.c) become `board_back_stage_widened_at` with the play aspect. Its
  five `board_back_4x3()` gates need the view zoomed by the play aspect. The 2D Backgrounds setting
  (`recomp_bg_zoom_2d`) also chooses play writes, so it has to be one of the settings a match checks.
- **Mario Party 3**: the board's and the duel board's camera clamps (`map_past_4x3` in background.c and
  duel_background.c), the backdrop model's widening (backdrops.c), Cheep Cheep Chase's water, props and braziers (its
  patch and us.toml's hooks), the Tidal Toss wall's radius, the board's hide test and the Lakitu's x in us.toml. The
  rest only draw: the 2D background's zoom, the split screens' edges (widescreen.c) and recomp_api.cpp's list
  rewriters.

### The desync checker

Each agreed frame every copy hashes RDRAM in 256 buckets of 32 KB (8 MB; a 4 MB game uses the first 128), with the
game's noise list blanked first: the ranges that differ between copies without the game going out of step (a copy's own
pad buffers, the audio thread's state, the stack the scheduler leaves behind). Every range in a noise list has its
reason beside it. A range with `when=<bit>` is noise only on frames the game sets that bit of its noise mask (a buffer that is only
scratch in one scene). A game can also add ranges each frame (`dynamic_noise`), for things like a heap block that
moves. The
digests go to the host with the pads; a copy whose differ from the host's is out of step. It hashes whichever RDRAM is
live, so a build with several games in it needs no second checker.

On the first difference each copy writes its RDRAM to `MPNET_LOG/autopsy-f<frame>-seat<N>.bin` (with `MPNET_SNAPS=<n>`
the copy keeps the last `n` frames of RDRAM, so the dump is the very frame the difference arose in, not a few later).
`tools/netplay/` compares two dumps by area and names the noise ranges they fall in.

### Repair, then restart

A difference is repaired before anyone sees it, when it is small:

1. Host and guest pick a frame a little ahead (`agreed + min(2 * delay + 6, 120) + 15`), both stop there and snapshot
   RDRAM with the noise blanked.
2. The guest sends its 256 area hashes; the host answers which areas differ (more than 100: too many, go to step 5).
3. For those areas the guest asks the hashes of each 256-byte piece, then only the pieces that differ, and writes them
   into its RDRAM outside the noise ranges.
4. The guest checks the areas again and both play on. Three tries; the count starts over after 60 clean frames.
5. When repair fails, takes over 20 s, or the tries run out, the host starts everyone again from the last turn's save:
   `turn_save()` on the host, sent as a blob, `restart()` on every copy, and lockstep starts over at the next
   generation. At most three restarts a match; after that, or when the game has no turn save, the match ends.

`MPNET_NO_REPAIR=1` skips straight to the restart.

### Recording and replay (a test tool)

`MPNET_RECORD=<file>` writes every agreed frame: a header (`u32 'MPNR'`, `u32` 2, seat, seats, delay, the play aspect
as an `f32`, the game's id; version 1 had no aspect),
then per frame `u32` frame, the 13 agreed input words and the `u64` digest; `u32 0xFFFFFFFF` marks a restart.
The save the match started from goes beside it as `<file>.save`. `MPNET_REPLAY=<file>` plays a recording back alone,
on that save, and reports the first frame whose digest is not the recorded one. The host's play options are not in the
recording: replay with the same ones.

### Running it

Nothing in a release starts netplay: no game calls it yet, and with no `MPNET_*` variable set the native does nothing.
For a test, set these before the game starts:

| Variable | Meaning |
| --- | --- |
| `MPNET_HOST=<port>` | host on this UDP port |
| `MPNET_JOIN=<host:port>` | join a host |
| `MPNET_REPLAY=<file>` | play a recording back |
| `MPNET_SEATS` | players the host waits for (2 to 4, default 2) |
| `MPNET_PORT` | a guest's own UDP port (default: any) |
| `MPNET_SEAT` | the seat a guest asks for (default: the next free one) |
| `MPNET_PORTS` | which seat and controller each game port takes, `seat.controller` or `-`, e.g. `0.0,1.0,-,-` |
| `MPNET_DELAY` | input delay in frames, 0 (default) from ping |
| `MPNET_KEY` | the match's key; copies with another are not heard |
| `MPNET_LOG=<dir>` | `netplay-seat<N>.txt` and the RDRAM dumps go here |
| `MPNET_NOISE=<file>` | more noise ranges, a line each: `<start> <end> [when=<bit>] <reason>` (hex addresses; the reason may be a `# comment`) |
| `MPNET_RECORD=<file>` | record the match |
| `MPNET_DUMP_AT=<frame>` | dump RDRAM at that frame too |
| `MPNET_BREAK_AT=<frame>[@<addr>]` | change a byte on purpose at that frame (tests the checker and repair) |
| `MPNET_SNAPS=<n>` | keep `n` frames of RDRAM, so a dump is the frame of the difference |
| `MPNET_NO_REPAIR=1` | restart instead of repairing |
| `MPNET_GIVE_UP=<s>` | seconds of silence before a match ends (default 60) |
| `MPNET_PADS=<source>` | test: controller 1 is an emulated player: `random:SEED[:HOLD]`, `script:FILE` or `record:FILE[@PORT]` (below) |
| `MPNET_LAG=<file>` | test: a line per frame, `<frame> <asked_us> <played_us> <delay>`, for the harness's lag numbers |

### Hooking a game in

A game fills `mp_netplay::hooks()` (`src/netplay/engine_native.h`) before its first frame: its noise list, its play
options and how to apply them, the settings that must match, its turn save and restart, a held screen while waiting,
and a message box. The engine fills in the rest of `netplay::Game` itself: the game's id and RDRAM, the program, ROM
and mods for the game check, and the save every copy plays on.

The game's own patch calls the native `mp_netplay_flush(io)` from its once-a-frame pad flush, and lists it in the
game's `syms.ld` (an engine patch must not call a new native, or every game that has not listed it fails to build):
`io` holds this frame's facts, two reads and an error word per controller; the native swaps in the agreed frame by game
port and returns 1, or 2 on the first frame after a restart, or 0 when netplay is off and `io` is unchanged.

Its play readers (Window shapes in a match, above) call `f32 mp_play_aspect_ratio(void)`. The game lists that in
its `syms.ld` too, and passes it to `board_back_stage_widened_at`.

When it returns non-zero the patch also sets `prc_zero_dead_stack = 1` (`patches/process.c`): a process that yields
then zeroes the stack below its stack pointer. The bytes left there from deeper calls differ between copies (a
different path to the same state leaves different garbage) and would read as a difference; zeroed, they cannot. It is
0 by default, so a game not in a match is unchanged.

### Testing the core

`src/netplay/CMakeLists.txt` builds the core alone and `netplay_loopback`: two copies on one PC over `127.0.0.1` with a
fake RDRAM, no game. It checks that pads arrive by port, that the delay is set from ping, that a match survives 20%
packet loss, that a planted difference is caught at its frame, repaired 256 bytes at a time and dumped, that a
difference with repair off restarts both from the turn save, that a guest with another ROM is refused with the reason,
that a recording replays with no difference from the match's save, that three copies with 4:3, 21:9 and 16:9 windows
all play by 21:9 (and their recording replays by it), and that a noise list reads its reasons. Engine CI builds and runs it on Linux and Windows.

```sh
cmake -S src/netplay -B build/netplay -DCMAKE_BUILD_TYPE=Release
cmake --build build/netplay
build/netplay/netplay_loopback          # or name tests: pads delay loss repair restart refused replay aspect noise
```

## The harness: emulated players

Online play is tested by emulating players, automatically. Two layers share the network emulator, the pads and the
lag numbers:

1. **No game, no GPU, in engine CI on every pull request.** `tools/netplay/emu.py` starts 2 to 4 `netplay_emu`
   processes (`src/netplay/test/emu_player.cpp`: the core and a made-up game, paced at 60 frames a second and set up
   by `MPNET_*` as a game is) and puts `tools/netplay/relay.py`, the network emulator, between every guest and the
   host. Its `ci` suite is what the CI's netplay job runs, on Linux and Windows:

   | Run | Players | Network |
   | --- | --- | --- |
   | 2p clean | 2 | none added |
   | 2p, 3p, 4p bad | 2, 3, 4 | 90 ms each way, 40 ms jitter, 3% loss, 1% duplicated, 2% reordered |
   | 4p bad, drop and router | 4 | bad; seat 2 drops for 3 s, seat 3 sits behind a router and comes back from a new port |
   | 2p awful | 2 | 180 ms, 90 ms jitter, 10% loss |
   | 2p checker | 2 | a byte planted at frame 300: the run passes only if the host finds it at that very frame |

   A run passes when every copy played every frame, the host found no difference, nobody restarted, the recordings
   are the same frame for frame, and the lag is within `tools/netplay/lag_limits.json` for its network (a run with a
   drop is held to sync only: its stall is the drop). A failure names the first differing frame and the 32 KB buckets
   each guest's memory differs from the host's in, from the copies' RDRAM at that frame, and keeps the run's folder
   (CI uploads it). By hand:

   ```sh
   cmake -S src/netplay -B build/netplay -DCMAKE_BUILD_TYPE=Release && cmake --build build/netplay
   python -I tools/netplay/emu.py --emu build/netplay --suite ci
   python -I tools/netplay/emu.py --emu build/netplay --seats 4 --profile bad --seed 7 --frames 3600        --outage 2:20-25 --nat 3:5 --pads 1:script:my-pads.txt
   ```

2. **The game itself, through gpu-queue.** `tools/netplay/np_test.py` starts a copy of a real game per player on one
   machine. `--profile bad --seed 7` puts the same network emulator between them (`--outage`, `--nat` as above),
   `--pads SEAT:SOURCE` makes a seat an emulated player, `--seat-aspect SEAT:Expand` and `--seat-window SEAT:WxH` (the
   window's size, e.g. `--seat-window 2:1680x720` for 21:9) give copies different window shapes, and `--seat-option` different host options. Its report says PASS or the first differing frame with
   rdiff.py's account of the memory, and the lag. Several copies of a game on one GPU are heavy: bots run it as a
   gpu-queue job at their card's priority.

**Bots run both on every netplay card**: `emu.py --suite ci` before landing anything under `src/netplay` or
`tools/netplay` (CI runs it again on the pull request), and a game's np_test.py run over `--profile bad` with emulated
pads when the change touches a game's hook or noise list, and before each game's release card.

### Emulated pads (`MPNET_PADS`)

A copy with `MPNET_PADS` set plays controller 1 from the source instead of its own controller (`src/netplay/pads.h`):

- `random:SEED[:HOLD]`: seeded random buttons and stick, each held `HOLD` frames (default 6), never Start.
- `script:FILE`: lines `<frame> <buttons> [<stick x> <stick y>]`, each held until the next line's frame. Buttons are
  `-`, names joined by `+` (`A B Z START DU DD DL DR L R CU CD CL CR`) or a hex number. `#` starts a comment.
- `record:FILE[@PORT]`: game port `PORT`'s pads (default: the seat's number) from an `MPNET_RECORD` recording. Played
  with the delay it was made with, a seat gives back exactly the pads it had.

The source is asked for the frame a report is for (the frame number plus the delay), so the same source gives the same
agreed pads on every run.

### The lag numbers (`MPNET_LAG`, `tools/netplay/lag.py`)

Each copy logs, per frame, when the game's flush handed the core its pads and when the core gave back the frame to
play, on the machine's steady clock (one clock for every process on the PC). From those logs:

| Number | What it is |
| --- | --- |
| input delay | frames from a pad being reported to the frame it is played in |
| stall ms per minute | hitches: the worst copy's time its frames came later than one frame after the last (beyond 4 ms of slack), per minute of play. What a player sees as the game stopping |
| longest stall | the longest single hitch, any copy |
| in the core | time inside the core per frame (the fingerprint and waiting for the others' pads), p50, p95 and max. A copy with time to spare waits inside its frame and keeps its rate, so it is no hitch by itself, but it is frame time a game no longer has |
| input to screen | from a copy handing over its pad to the last copy playing the frame that carries it: p50, p95, max, in ms and in frames. Add the game's own drawing for what a player sees |

`emu.py` reports them for every run and fails a run past its profile's limits; `np_test.py` reports them for a game.
The limits are set from measured runs with room for a busy CI runner; the lag card (A7) tightens them as it cuts lag.
