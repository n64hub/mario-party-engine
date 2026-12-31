"""One-command netplay determinism test: two (or more) copies of the game play side by side in step, and the first
frame where they differ is taken apart automatically.

python -I np_test.py [SECONDS=200] --exe GAME.exe [--game-id ID] [--config-dir DIR] [--copies DIR] [--out DIR]
                  [--seats N] [--every MS=1000] [--args "..."] [--noise FILE | --no-noise] [--syms FILE]
                  [--delay D] [--ports MAP] [--break-at F[@ADDR]] [--dump-at F] [--snaps N=48] [--no-repair]
                  [--give-up SECS] [--join-port P] [--drop SEAT:S] [--rejoin SEAT:S] [--mods a,b]
                  [--crash SEAT:FRAME] [--back SECS] [--back-asks] [--back-without A,B]
                  [--seat-mods SEAT:+a,-b] [--seat-option SEAT:key=value] [--seat-config SEAT:modid]
                  [--seat-save SEAT:new|FILE] [--seat-rm SEAT:file] [--aspect Original|Expand]
                  [--seat-aspect SEAT:Original|Expand] [--seat-window SEAT:WxH] [--profile NAME] [--seed S] [--outage SEAT:A-B]
                  [--nat SEAT:SECS] [--hold SEAT:A-B] [--pads SEAT:SPEC]
                  [--keep-copies] [--fresh-copies] [--replay FILE]

--exe GAME.exe: the game's program. Its folder is copied into the test copies (COPIES\\A, B, ...), never run.
--config-dir DIR: where the game keeps its settings, ROM, saves and mods (default: the program's folder when it
holds portable.txt, else %LOCALAPPDATA%\\<program name>). Read only: a new copy takes them from there.
--game-id ID: the game's id, which names its saves (saves/ID.bin, and saves/ID/online.bin, the save every copy
plays the match on). Default: the name of the one ROM (.z64) in the config folder, without .z64.
--copies DIR: where the test copies live (default: mpnet-copies in the system's temp folder). A copy is portable
(portable.txt): its own settings, saves, mods.json and mods folder. It holds the ROM: keep it out of git.
--args "...": more command-line arguments for every copy's game.
--seats N: copies in the match (default 2). Seat 0 hosts (MPNET_HOST), the others join it on 127.0.0.1 (MPNET_JOIN),
with a random MPNET_KEY. Every copy keeps the last --snaps frames of memory (MPNET_SNAPS, default 48, 8 MB each)
so that the first differing frame is saved everywhere, for rdiff.
--every MS: a screenshot of each copy's window every MS ms (0: none), into seatN\\frames.
--noise FILE: the game's noise list (MPNET_NOISE; lines "0xSTART 0xEND [when=N] reason"). --no-noise: no file
(the game's built-in list still applies).
--delay D: every player's least input delay, D frames (MPNET_DELAY): what a seat reports at frame N is used at frame
N + D or later. Without it (or with --delay auto) each seat gets the least that does not stall.
--ports MAP: which seat's controller plays each game port (MPNET_PORTS, "seat.controller" per port, "-" none,
e.g. 0.0,1.0,-,-).
--break-at F[@ADDR]: checker test: seat 1 changes a byte of its memory at frame F (MPNET_BREAK_AT, at ADDR if
given); the report must FAIL there. --no-repair: the host doesn't repair a seat that differs (MPNET_NO_REPAIR), so
the match restarts from the turn save, or ends.
--dump-at F: every copy also saves its memory at frame F (MPNET_DUMP_AT).
--give-up SECS: how long a copy waits for a missing player before the match ends (MPNET_GIVE_UP; the core's
default is 60).
--join-port P: the guests join 127.0.0.1:P instead of the host's own port: start a network emulator there
(relay.py, which forwards to the host's port; the run prints it) to play over a bad line.
--drop SEAT:S: that copy's game is closed after S seconds, as if the player left.
--rejoin SEAT:S: that copy's game closes after S seconds and starts again 3 s later; its second game's output is
seatN, the first's seatNfirst.
--crash SEAT:FRAME: that copy ends as a crash would at that frame of the match (MPNET_CLOSE_AT), and starts again
--back SECS (3) later with nothing but MPNET_RETURN=1, so it must find its own way back into the match
(docs/netplay.md, A player's return). The match that starts again is a recording of its own on every copy
(inputs.rec.<n>), and the report compares those as well. --back-asks: it starts as a player's would, without
MPNET_RETURN and at the launcher, and asks "Return to your match?"; whoever runs the test answers it.
--back-without A,B: the returning copy starts without these environment variables (a test's own way into a party,
which a player's game has not got: what they set must come back with the match).
--mods a,b: exactly these mods on in every copy (mods.json), for the run. --seat-mods SEAT:+a,-b /
--seat-option SEAT:key=value / --seat-config SEAT:modid (game-set tests, each may be given more than once): that
copy gets mod a turned on and b off, a general.json option changed, or a made-up mod_config/modid.json (as if that
mod's options were changed). The host must refuse such a copy: the report prints each "refused" line. Every file
changed is put back afterwards.
--seat-save SEAT:new / SEAT:FILE: that copy starts with no save at all (new), or with FILE as its save; put back
afterwards. Every copy's own save is checked before and after: it must be unchanged (every copy, the host too, plays
on the host's save, in saves/ID/online.bin), and the online saves must end the same.
--seat-rm SEAT:file: delete that file from the copy's mods folder for the run (a missing mod); put back afterwards.
--aspect Original|Expand: every copy's Aspect Ratio setting (graphics.json). --seat-aspect SEAT:Original|Expand:
that copy's alone. --seat-window SEAT:WxH: that copy's window opens at W by H (the game's --window), so copies with
windows of different shapes play one match (with Expand: --seat-window 1:1280x720 --seat-window 2:1680x720).
--profile NAME: play over the network emulator (relay.py, in this process): every guest reaches the host through a
link of its own with that profile's conditions both ways (clean, lan, good, bad, awful), seeded by --seed (default 1),
and in a match of 3-4 every two guests have a link of their own too (as emu.py's).
--outage SEAT:A-B: that guest's link carries nothing from A to B seconds after the relay starts (the player drops
and comes back). --nat SEAT:SECS: that guest is behind a router whose mapping goes after SECS quiet seconds.
--hold SEAT:A-B: that copy's game is stopped from A to B seconds after the copies started, then carries on (a laptop
that sleeps, a PC that hitches: SIGSTOP and SIGCONT; NtSuspendProcess on Windows); give it again for more stops. It sends nothing meanwhile, so with
--nat SEAT:SECS shorter than B - A its router forgets it and its next packet comes from a new port. An --outage alone
never does that: a running game sends every frame, into the outage too.
--pads SEAT:SPEC: that copy's controller 1 is an emulated player (MPNET_PADS: random:SEED[:HOLD], script:FILE or
record:FILE[@PORT]), every copy's own controllers left as they are.
Every copy logs its frames' timing (MPNET_LAG, seatN\\lag.txt); the report gives the lag (lag.py): input delay,
stalls, and the time from a pad to the last copy playing its frame.
--keep-copies: don't refresh the copies from the game first. --fresh-copies: make them again from nothing.
--replay FILE: no match; one copy (A) plays FILE back (MPNET_REPLAY) for SECONDS, into OUT\\replay, and the core
checks every frame's fingerprint against the recording's.

1. Makes or refreshes the portable test copies (program files and mods from the game; settings and saves only the
   first time). Test copies play muted.
2. Starts one game per copy, a second apart, unfocused. Each records the match (MPNET_RECORD, seatN\\inputs.rec)
   and logs to seatN\\netplay-seatN.txt (MPNET_LOG). Copies read controllers only while their window has focus
   (SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS=0), so a person can play any seat by clicking its window.
3. After SECONDS, closes the games it started (by their process).
4. Report: PASS, or the first differing frame the host found, the repairs and restarts, rdiff.py's list of what the
   differing memory is, and the screenshot taken nearest the moment the host logged it. Also the frames each copy
   recorded, whether all recordings are the same, and the saves.
Output: OUT (default: mpnet-test-<time> in the system's temp folder)\\seat0, seat1, ... and report.txt. Holds game
memory and screenshots: never in git.

From drwienerful's mario-party-netplay-handover (tools/np_test.py), Copyright (C) 2026 drwienerful,
GPL-3.0-or-later. Adapted to the engine's netplay core (MPNET_*): network play on 127.0.0.1 is the only mode, the
game and its folders are arguments, and the copies are started directly (his watch.py and np_testcopy.py are not
here). Gone on purpose, as the core has no such thing: shared-memory pairing (--net is always on), --loose, invite
codes and the mailbox (--codes, --mailbox, --manual-codes, --auto-seats, --seat-want), UPnP (--upnp, --upnp-fake),
the mod download (--auto-accept, --no-host-save), the fake pad (--fake-pad, --fake-mode, --idle-pad), the chaos relay
(--chaos, --outage: see --join-port), --build (the core is built with the engine), --speed (a game's test mod), and
--window. --record is always on. The core logs no network wait times, so the report has none.
"""
import glob
import hashlib
import json
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import lag  # noqa: E402
import np_record  # noqa: E402
import relay  # noqa: E402

MARKER = 'np_test-copy.txt'  # in every copy this tool made: only those are ever deleted (--fresh-copies)


def opt(args, name, default=None):
    return args[args.index(name) + 1] if name in args and args.index(name) + 1 < len(args) else default


def per_seat(args, flag):
    """Every "--flag SEAT:value" given, as (seat, value)."""
    return [(int(args[i + 1].split(':', 1)[0]), args[i + 1].split(':', 1)[1]) for i in range(len(args) - 1)
            if args[i] == flag and ':' in args[i + 1]]


def seat_args(args, game_args, s):
    """Seat s's game command line: --args, and --window WxH for each --seat-window s:WxH (its window's size)."""
    out = list(game_args)
    for k, size in per_seat(args, '--seat-window'):
        if k == s:
            out += ['--window', size]
    return out


def sync_tree(src, dest, skip=()):
    """Copies src into dest: files that are new or changed (size or time); leaves dest's other files alone."""
    for root, dirs, files in os.walk(src):
        rel = os.path.relpath(root, src)
        if rel == '.':
            dirs[:] = [d for d in dirs if d not in skip]
        os.makedirs(os.path.join(dest, rel), exist_ok=True)
        for f in files:
            a, b = os.path.join(root, f), os.path.join(dest, rel, f)
            sa = os.stat(a)
            if os.path.exists(b):
                sb = os.stat(b)
                if sb.st_size == sa.st_size and int(sb.st_mtime) == int(sa.st_mtime):
                    continue
            shutil.copy2(a, b)


def make_copy(exe, config_dir, dest, keep=False, fresh=False):
    """A portable test copy of the game in dest: its program files and mods, and (new copies only) its settings,
    ROM and saves. The game's own folders are only read."""
    if fresh and os.path.exists(os.path.join(dest, MARKER)):
        shutil.rmtree(dest)
    new = not os.path.exists(os.path.join(dest, os.path.basename(exe)))
    if keep and not new:
        return
    prog = os.path.dirname(os.path.abspath(exe))
    portable_game = os.path.normcase(os.path.abspath(config_dir)) == os.path.normcase(prog)
    sync_tree(prog, dest, skip=() if new or not portable_game else ('saves', 'mod_config'))
    open(os.path.join(dest, MARKER), 'w').write('a test copy made by np_test.py; it may be deleted\n')
    open(os.path.join(dest, 'portable.txt'), 'a').close()
    if not portable_game and os.path.isdir(config_dir):
        if new:
            for name in os.listdir(config_dir):
                p = os.path.join(config_dir, name)
                if os.path.isfile(p) and name.lower().endswith(('.json', '.z64', '.n64', '.v64')):
                    shutil.copy2(p, dest)
            for d in ('saves', 'mod_config'):
                if os.path.isdir(os.path.join(config_dir, d)):
                    sync_tree(os.path.join(config_dir, d), os.path.join(dest, d))
        if os.path.isdir(os.path.join(config_dir, 'mods')):
            sync_tree(os.path.join(config_dir, 'mods'), os.path.join(dest, 'mods'))
    sp = os.path.join(dest, 'sound.json')  # test copies play muted; the fingerprints don't include the sound output
    snd = json.load(open(sp)) if os.path.exists(sp) else {}
    snd['main_volume'] = 0
    json.dump(snd, open(sp, 'w'), indent=4)


def default_config_dir(exe):
    prog = os.path.dirname(os.path.abspath(exe))
    if os.path.exists(os.path.join(prog, 'portable.txt')):
        return prog
    return os.path.join(os.environ.get('LOCALAPPDATA', prog), os.path.splitext(os.path.basename(exe))[0])


def start_game(exe, cwd, env, log, game_args):
    si = None
    if os.name == 'nt':
        si = subprocess.STARTUPINFO()
        si.dwFlags |= 1      # STARTF_USESHOWWINDOW
        si.wShowWindow = 4   # SW_SHOWNOACTIVATE: never takes the focus from the person at the PC
    return subprocess.Popen([exe] + game_args, cwd=cwd, env=env, stdout=log, stderr=subprocess.STDOUT, startupinfo=si)


def close_game(p):
    """Closes a game this tool started: asks its windows to close, then ends its process (that one only)."""
    if p.poll() is not None:
        return
    if os.name == 'nt':
        import np_video
        for h in np_video.windows_of([p.pid]):
            np_video.u32.PostMessageW(h, 0x0010, 0, 0)  # WM_CLOSE
    try:
        p.wait(10)
    except subprocess.TimeoutExpired:
        p.kill()
        try:
            p.wait(60)  # a busy PC can take well over 10 s to end a killed game
        except subprocess.TimeoutExpired:
            print('game %d has not ended 60 s after it was killed: carrying on to the report' % p.pid, flush=True)


def per_seat_holds(args):
    """Every --hold SEAT:A-B given: seat -> its stops, as (from, to) seconds."""
    holds = {}
    for s, v in per_seat(args, '--hold'):
        holds.setdefault(s, []).append(tuple(float(x) for x in v.split('-', 1)))
    return holds


def stop_at(stops, now):
    """The stop of `stops` that `now` is in, None when the game runs."""
    return next(((a, b) for a, b in stops if a <= now < b), None)


def hold_game(p, stop):
    """Stops (stop=True) or continues a game this tool started: that process only, the way a laptop sleeps."""
    if p.poll() is not None:
        return
    if os.name != 'nt':
        import signal
        os.kill(p.pid, signal.SIGSTOP if stop else signal.SIGCONT)
        return
    import ctypes
    k32, ntdll = ctypes.WinDLL('kernel32', use_last_error=True), ctypes.WinDLL('ntdll')
    k32.OpenProcess.restype = ctypes.c_void_p
    h = k32.OpenProcess(0x0800, False, p.pid)  # PROCESS_SUSPEND_RESUME
    if not h:
        raise OSError(ctypes.get_last_error(), 'OpenProcess of the game %d' % p.pid)
    try:
        status = (ntdll.NtSuspendProcess if stop else ntdll.NtResumeProcess)(ctypes.c_void_p(h))
        if status:
            raise OSError('%s: 0x%08x' % ('NtSuspendProcess' if stop else 'NtResumeProcess', status & 0xffffffff))
    finally:
        k32.CloseHandle(ctypes.c_void_p(h))


def screenshot(p, folder, t_ms):
    if os.name != 'nt' or p.poll() is not None:
        return
    import np_video
    wins = np_video.windows_of([p.pid])  # windows of this process only: never the screen
    if wins:
        os.makedirs(folder, exist_ok=True)
        np_video.shot(wins[0], os.path.join(folder, 't%07d.png' % t_ms))


def file_code(p):
    return hashlib.sha256(open(p, 'rb').read()).hexdigest()[:16] if os.path.exists(p) else 'none'


def log_lines(path):
    """A copy's netplay log, without the "[netplay seat N] " in front."""
    if not os.path.exists(path):
        return []
    return [re.sub(r'^\[netplay seat \d+\] ', '', line) for line in open(path, errors='replace').read().splitlines()]


def seat_log(out, s):
    found = sorted(glob.glob(os.path.join(out, 'seat%d' % s, 'netplay-seat*.txt')))
    return found[0] if found else os.path.join(out, 'seat%d' % s, 'netplay-seat%d.txt' % s)


def run_rdiff(a, b, noise, game_id, syms, top):
    cmd = [sys.executable, '-I', os.path.join(HERE, 'rdiff.py'), a, b, '--top', str(top), '--game-id', game_id]
    if noise:
        cmd += ['--noise', noise]
    if syms:
        cmd += ['--syms', syms]
    return subprocess.run(cmd, capture_output=True, text=True).stdout.splitlines()


def main():
    args = sys.argv[1:]
    if '--help' in args or '--exe' not in args:
        sys.exit(__doc__)
    secs = args[0] if args and not args[0].startswith('--') else '200'
    exe = os.path.abspath(opt(args, '--exe'))
    if not os.path.exists(exe):
        sys.exit('no such program: ' + exe)
    config_dir = opt(args, '--config-dir') or default_config_dir(exe)
    game_id = opt(args, '--game-id')
    if not game_id:
        roms = glob.glob(os.path.join(config_dir, '*.z64'))
        if len(roms) != 1:
            sys.exit('--game-id: give the game id (found %d ROMs in %s)' % (len(roms), config_dir))
        game_id = os.path.basename(roms[0])[:-4]
    seats = int(opt(args, '--seats', '2'))
    every = int(opt(args, '--every', '1000'))
    noise = None if '--no-noise' in args else opt(args, '--noise')
    if noise:
        noise = os.path.abspath(noise)
    syms = opt(args, '--syms')
    game_args = opt(args, '--args', '').split()
    temp = tempfile.gettempdir()
    copies_dir = opt(args, '--copies') or os.path.join(temp, 'mpnet-copies')
    out = os.path.abspath(opt(args, '--out') or os.path.join(temp, 'mpnet-test-' + time.strftime('%Y%m%d-%H%M%S')))
    os.makedirs(out, exist_ok=True)
    report = open(os.path.join(out, 'report.txt'), 'w')

    def say(*a):
        line = ' '.join(str(x) for x in a)
        print(line, flush=True)
        report.write(line + '\n')
        report.flush()

    copies = [os.path.join(copies_dir, chr(ord('A') + s)) for s in range(1 if '--replay' in args else seats)]
    for c in copies:
        make_copy(exe, config_dir, c, keep='--keep-copies' in args, fresh='--fresh-copies' in args)
    for c in copies:
        gp = os.path.join(c, 'graphics.json')  # --aspect Original|Expand: the copies' Aspect Ratio
        if '--aspect' in args:
            g = json.load(open(gp)) if os.path.exists(gp) else {}
            g['ar_option'] = opt(args, '--aspect')
            json.dump(g, open(gp, 'w'), indent=4)
    for s, aspect in per_seat(args, '--seat-aspect'):
        gp = os.path.join(copies[s], 'graphics.json')
        g = json.load(open(gp)) if os.path.exists(gp) else {}
        g['ar_option'] = aspect
        json.dump(g, open(gp, 'w'), indent=4)
    copy_exe = [os.path.join(c, os.path.basename(exe)) for c in copies]
    base_env = {k: v for k, v in os.environ.items() if not k.startswith('MPNET_')}
    base_env['SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS'] = '0'
    if noise:
        base_env['MPNET_NOISE'] = noise

    if '--replay' in args:
        rec = os.path.abspath(opt(args, '--replay'))
        d = os.path.join(out, 'replay')
        os.makedirs(d, exist_ok=True)
        env = dict(base_env, MPNET_REPLAY=rec, MPNET_LOG=d)
        say('replaying %s in copy %s for %s s ...' % (rec, copies[0], secs))
        p = start_game(copy_exe[0], copies[0], env, open(os.path.join(out, 'replay.log'), 'w'), game_args)
        t0 = time.time()
        while time.time() - t0 < float(secs) and p.poll() is None:
            if every:
                screenshot(p, os.path.join(d, 'frames'), int((time.time() - t0) * 1000))
            time.sleep(max(every, 500) / 1000)
        close_game(p)
        logs = sorted(glob.glob(os.path.join(d, 'netplay-seat*.txt')))
        lines = log_lines(logs[0]) if logs else ['no netplay log (did the game start? see replay.log)']
        for line in lines:
            say('   ', line)
        diff = [x for x in lines if 'DIFFERENT from the recording' in x]
        say('FAIL: %s' % diff[0] if diff else 'PASS: every replayed frame matched the recording' if logs else 'FAIL')
        return

    restore = []  # (path, old bytes or None) to put back after the run

    def keep(path):
        restore.append((path, open(path, 'rb').read() if os.path.exists(path) else None))

    def set_mods(c, on=None, add=(), off=()):
        mp = os.path.join(c, 'mods.json')
        if not any(p == mp for p, _ in restore):
            keep(mp)
        m = json.load(open(mp)) if os.path.exists(mp) else {}
        mods = list(on) if on is not None else list(m.get('enabled_mods', []))
        mods = [x for x in mods if x not in off] + [x for x in add if x not in mods]
        m['enabled_mods'] = mods
        m['mod_order'] = list(m.get('mod_order', [])) + [x for x in mods if x not in m.get('mod_order', [])]
        json.dump(m, open(mp, 'w'), indent=4)

    if '--mods' in args:
        for c in copies:
            set_mods(c, on=[x for x in opt(args, '--mods').split(',') if x])
    for s, v in per_seat(args, '--seat-mods'):
        set_mods(copies[s], add=[m[1:] for m in v.split(',') if m.startswith('+')],
                 off=[m[1:] for m in v.split(',') if m.startswith('-')])
        say('seat %d: mods %s' % (s, v))
    for s, v in per_seat(args, '--seat-option'):
        gp = os.path.join(copies[s], 'general.json')
        keep(gp)
        g = json.load(open(gp)) if os.path.exists(gp) else {}
        k, val = v.split('=', 1)
        g[k] = val
        json.dump(g, open(gp, 'w'), indent=4)
        say('seat %d: %s set to %s' % (s, k, val))
    for s, v in per_seat(args, '--seat-config'):
        cp = os.path.join(copies[s], 'mod_config', v + '.json')
        os.makedirs(os.path.dirname(cp), exist_ok=True)
        keep(cp)
        json.dump({'storage': {'np_test_changed': 1}}, open(cp, 'w'), indent=4)
        say('seat %d: made-up options for mod %s' % (s, v))
    for s, v in per_seat(args, '--seat-rm'):  # a missing mod
        p = os.path.join(copies[s], 'mods', v)
        keep(p)
        if os.path.exists(p):
            os.remove(p)
        say('seat %d: removed mods/%s' % (s, v))
    own_save = [os.path.join(c, 'saves', game_id + '.bin') for c in copies]
    for s, v in per_seat(args, '--seat-save'):
        for p in (own_save[s], own_save[s] + '.bak'):
            keep(p)
            if os.path.exists(p):
                os.remove(p)
        if v != 'new':
            os.makedirs(os.path.dirname(own_save[s]), exist_ok=True)
            shutil.copyfile(v, own_save[s])
        say('seat %d: save %s' % (s, 'none (a new player)' if v == 'new' else v))
    save_before = [file_code(p) for p in own_save]
    online = [os.path.join(c, 'saves', game_id, 'online.bin') for c in copies]
    for p in online:  # the last run's online save: gone, so this run's must come from the host
        if os.path.exists(p):
            os.remove(p)

    port = 27000 + os.getpid() % 1000
    join_port = int(opt(args, '--join-port', port))
    net = None
    guest_port = {s: port + s for s in range(1, seats)}  # a guest's own port: where its pair links send
    pairs = [(a, b) for a in range(1, seats) for b in range(a + 1, seats)]
    if '--profile' in args:  # the network emulator: a link per guest and per two guests, its conditions both ways
        outages = {s: tuple(float(x) for x in v.split('-', 1)) for s, v in per_seat(args, '--outage')}
        nats = {s: float(v) for s, v in per_seat(args, '--nat')}
        cond = relay.PROFILES[opt(args, '--profile')]
        links = [relay.Link(name='seat%d' % s, target=('127.0.0.1', port), to_target=cond,
                            outages=[outages[s]] if s in outages else [], nat_timeout=nats.get(s))
                 for s in range(1, seats)]
        # the later guest sends on a pair's link, the earlier is its target (its own port)
        links += [relay.Link(name='pair%d-%d' % (a, b), target=('127.0.0.1', guest_port[a]), to_target=cond,
                             outages=[outages[s] for s in (a, b) if s in outages], nat_timeout=nats.get(b))
                  for a, b in pairs]
        net = relay.Relay(links, seed=int(opt(args, '--seed', '1'))).start()
        say("network: %s (seed %s) on every guest's link%s%s" % (
            opt(args, '--profile'), opt(args, '--seed', '1'),
            ''.join('; seat %d out %g-%g s' % (s, a, b) for s, (a, b) in sorted(outages.items())),
            ''.join('; seat %d behind a router (%g s)' % (s, t) for s, t in sorted(nats.items()))))
    pads = dict(per_seat(args, '--pads'))
    for spec in pads.values():  # the game plays on without a script it can't open, and never leaves the title
        if spec.startswith('script:') and not os.path.isfile(spec[7:]):
            sys.exit('no such script: ' + spec[7:])
    key = '0x%016x' % random.getrandbits(64)
    envs, procs = [], []
    drops = dict((s, float(v)) for s, v in per_seat(args, '--drop'))
    rejoins = dict((s, float(v)) for s, v in per_seat(args, '--rejoin'))
    crashes = dict((s, int(v)) for s, v in per_seat(args, '--crash'))
    back = float(opt(args, '--back', '3'))
    crashed = {}  # --crash: seat -> when its game was seen to have ended
    holds = per_seat_holds(args)
    held = {}  # seat -> its game, while --hold has it stopped
    for s, c in enumerate(copies):
        d = os.path.join(out, 'seat%d' % s)
        os.makedirs(d, exist_ok=True)
        env = dict(base_env, MPNET_SEAT=str(s), MPNET_SEATS=str(seats), MPNET_KEY=key, MPNET_LOG=d,
                   MPNET_RECORD=os.path.join(d, 'inputs.rec'), MPNET_SNAPS=opt(args, '--snaps', '48'),
                   MPNET_LAG=os.path.join(d, 'lag.txt'))
        if s == 0:
            env['MPNET_HOST'] = str(port)
        else:
            env['MPNET_JOIN'] = '127.0.0.1:%d' % (net.port('seat%d' % s) if net else join_port)
            if net:
                env['MPNET_PORT'] = str(guest_port[s])
                env['MPNET_PEER_VIA'] = ','.join('%d=127.0.0.1:%d' % (a, net.port('pair%d-%d' % (a, b)))
                                                 for a, b in pairs if b == s)
        if s in pads:
            env['MPNET_PADS'] = pads[s]
        if opt(args, '--delay', 'auto') != 'auto':
            env['MPNET_DELAY'] = opt(args, '--delay')
        for flag, name in (('--give-up', 'MPNET_GIVE_UP'), ('--ports', 'MPNET_PORTS'), ('--dump-at', 'MPNET_DUMP_AT')):
            if flag in args:
                env[name] = opt(args, flag)
        if '--no-repair' in args:
            env['MPNET_NO_REPAIR'] = '1'
        if '--break-at' in args and s == 1:
            env['MPNET_BREAK_AT'] = opt(args, '--break-at')
        if s in crashes:
            env['MPNET_CLOSE_AT'] = str(crashes[s])
        envs.append(env)
        procs.append(start_game(copy_exe[s], c, env, open(os.path.join(out, 'seat%d.log' % s), 'w'),
                                seat_args(args, game_args, s)))
        time.sleep(1)  # let the first one take its window before the next starts
    say('running %d copies of %s for %s s%s on UDP port %d%s ...' % (
        seats, game_id, secs, ', input delay ' + opt(args, '--delay') if '--delay' in args else '', port,
        ' (the guests join port %d: forward it to %d)' % (join_port, port) if join_port != port else ''))
    t0 = time.time()
    second = {}  # --rejoin: seat -> the second game
    found_at = None  # when the host's log first said DIFFERENT (seconds from t0), for the screenshot
    host_log = os.path.join(out, 'seat0', 'netplay-seat0.txt')
    next_shot = 0.0
    while time.time() - t0 < float(secs):
        now = time.time() - t0
        running = [p for p in procs + list(second.values()) if p.poll() is None]
        if not running and not any(s not in second for s in list(rejoins) + list(crashes)):
            break
        for s in crashes:
            if s not in crashed and procs[s].poll() is not None:
                crashed[s] = now
                say('copy %s crashed at %.0f s (exit code %s)' % (chr(65 + s), now, procs[s].returncode))
            if s in crashed and s not in second and now >= crashed[s] + back:
                say('copy %s starts its game again, to return to the match' % chr(65 + s))
                d = os.path.join(out, 'seat%dr' % s)
                os.makedirs(d, exist_ok=True)
                env = {k: v for k, v in envs[s].items() if k not in (
                    'MPNET_HOST', 'MPNET_JOIN', 'MPNET_SEAT', 'MPNET_SEATS', 'MPNET_KEY', 'MPNET_CLOSE_AT')
                       and k not in opt(args, '--back-without', '').split(',')}
                asks = '--back-asks' in args
                env.update(MPNET_RETURN='' if asks else '1', MPNET_LOG=d, MPNET_RECORD=os.path.join(d, 'inputs.rec'),
                           MPNET_LAG=os.path.join(d, 'lag.txt'))
                second[s] = start_game(copy_exe[s], copies[s], env, open(os.path.join(out, 'seat%dr.log' % s), 'w'),
                                       [a for a in seat_args(args, game_args, s) if not (asks and a == '--boot')])
        for s, at in list(drops.items()) + list(rejoins.items()):
            if now >= at and procs[s].poll() is None:
                close_game(procs[s])
                say('copy %s closed at %.0f s' % (chr(65 + s), time.time() - t0))
            if s in rejoins and s not in second and now >= at + 3:
                say('copy %s starts its game again' % chr(65 + s))
                d = os.path.join(out, 'seat%dr' % s)
                os.makedirs(d, exist_ok=True)
                env = dict(envs[s], MPNET_LOG=d, MPNET_RECORD=os.path.join(d, 'inputs.rec'))
                second[s] = start_game(copy_exe[s], copies[s], env, open(os.path.join(out, 'seat%dr.log' % s), 'w'),
                                       seat_args(args, game_args, s))
        for s, stops in holds.items():
            p, stop = second.get(s, procs[s]), stop_at(stops, now)
            if s not in held and stop and p.poll() is None:
                hold_game(p, True)
                held[s] = p
                say('copy %s stopped at %.1f s (--hold %g-%g)' % (chr(65 + s), now, *stop))
            elif s in held and not stop:
                hold_game(held.pop(s), False)
                say('copy %s carries on at %.1f s' % (chr(65 + s), now))
        if found_at is None and os.path.exists(host_log) and 'DIFFERENT' in open(host_log, errors='replace').read():
            found_at = now
        if every and now >= next_shot:
            ms = int(now * 1000)
            for s, p in enumerate(procs):
                if s in held:  # a stopped game never answers PrintWindow: the run would hang with it stopped
                    continue
                screenshot(second.get(s, p), os.path.join(out, 'seat%d' % s, 'frames'), ms)
            next_shot = now + every / 1000
        time.sleep(0.2)
    for p in held.values():  # a stopped game can't close: it carries on first
        hold_game(p, False)
    for p in procs + list(second.values()):
        close_game(p)
    if net:
        say('network: %s' % json.dumps(net.stats()))
        net.stop()
    for s in second:  # the second game's folder becomes the copy's (the first: seatNfirst)
        os.rename(os.path.join(out, 'seat%d' % s), os.path.join(out, 'seat%dfirst' % s))
        os.rename(os.path.join(out, 'seat%dr' % s), os.path.join(out, 'seat%d' % s))
        if os.path.isdir(os.path.join(out, 'seat%dfirst' % s, 'frames')):
            shutil.move(os.path.join(out, 'seat%dfirst' % s, 'frames'), os.path.join(out, 'seat%d' % s, 'frames'))

    for s, c in enumerate(copies):  # own saves: a guest's must not change; every copy's online save the host's
        after = file_code(own_save[s])
        say('seat %d own save: %s -> %s (%s); online save %s' % (
            s, save_before[s], after, 'unchanged' if after == save_before[s] else 'CHANGED', file_code(online[s])))
        if after != save_before[s]:
            say('FAIL: seat %d changed its own save (every copy, the host too, plays on online.bin)' % s)
    codes = {file_code(p) for p in online}
    say('online saves: %s' % ('the same on every copy' if len(codes) == 1 and 'none' not in codes else
                              'DIFFERENT or missing'))
    for path, old in reversed(restore):
        if old is None:
            if os.path.exists(path):
                os.remove(path)
        else:
            os.makedirs(os.path.dirname(path), exist_ok=True)
            open(path, 'wb').write(old)

    # ---- Report ----
    logs = [log_lines(seat_log(out, s)) for s in range(seats)]
    for s in range(seats):
        if not logs[s]:
            say('NOTE: seat %d wrote no netplay log (did the game start? see seat%d.log)' % (s, s))
            continue
        if not any(x.startswith(('everyone is in', 'in: seat')) for x in logs[s]):
            say('NOTE: seat %d never played together with the others' % s)
        for line in logs[s]:  # the game sets (what differed), the ping and delay, repairs, restarts, the end
            if (line.startswith(('everyone is in', 'in: seat', 'ping ', 'refused', 'restart ', 'the match is over'))
                    or re.match(r'seat \d+(?: refused| repaired|: same game|: the repair|: repair)', line)
                    or 'takes seat' in line
                    or 'areas of 32 KB differ' in line or "didn't take" in line or 'starts again' in line):
                say('seat %d: %s' % (s, line))
        if any('stopped answering' in x for x in logs[s]):
            say('WARNING (seat %d): a copy stopped answering; the comparison after that is incomplete' % s)
    if crashes:  # the match before the crash is compared too, below: the crashed copy's from its first game
        # each start of the match is a recording of its own, "inputs.rec.<generation>": the same names on every copy
        named = [{p.rsplit('.', 1)[1] for p in glob.glob(os.path.join(out, 'seat%d' % s, 'inputs.rec.*'))
                  if p.rsplit('.', 1)[1].isdigit()} for s in range(seats)]
        starts = sorted(set.union(*named), key=int)
        if len(crashed) != len(crashes) or not starts or any(n != named[0] for n in named):
            say('FAIL: the match did not start again on every copy (recordings: %s)' % [sorted(n) for n in named])
        for start in starts:
            again = []
            for s in range(seats):
                try:
                    again.append(np_record.load(os.path.join(out, 'seat%d' % s, 'inputs.rec.' + start)))
                except (OSError, ValueError):
                    again.append(None)
            counts = [np_record.frames(r) if r else 0 for r in again]
            say('the match after the return (%s): frames recorded per copy: %s' % (start, counts))
            if all(counts):
                same, lines = np_record.compare(again)
                say('the match after the return: %s' % ('identical' if same else 'DIFFERENT'))
                for line in lines:
                    say('   ', line)
            else:
                say('FAIL: a copy recorded nothing after the return')
    recs = []
    for s in range(seats):
        p = os.path.join(out, 'seat%d%s' % (s, 'first' if s in crashes and s in second else ''), 'inputs.rec')
        try:
            recs.append(np_record.load(p))
        except (OSError, ValueError):
            recs.append(None)
    frames = [np_record.frames(r) if r else 0 for r in recs]
    say('frames recorded per copy: %s' % frames)
    try:
        lags = lag.measure([lag.load(os.path.join(out, 'seat%d' % s, 'lag.txt')) for s in range(seats)], fps=None)
        its = lags.get('input_to_screen_ms', {})
        say('lag: input delay %s frames at %s frames/s; stalls %s ms a minute, the longest %s ms; a pad to the last '
            'copy playing it: p50 %s, p95 %s, max %s ms' % (
                lags.get('delay_frames'), lags.get('fps'), lags.get('stall_ms_per_min'), lags.get('longest_stall_ms'),
                its.get('p50'), its.get('p95'), its.get('max')))
    except OSError as e:
        say('lag: no timing logs (%s)' % e)
    if not all(frames):
        say('FAIL: a copy recorded nothing (did the match start? see seatN.log and seatN\\netplay-seatN.txt)')
        return
    same, lines = np_record.compare(recs)
    say('recordings: %d seats, %s' % (seats, 'identical' if same else 'DIFFERENT'))
    for line in lines:
        say('   ', line)
    first = None
    for line in logs[0]:
        m = re.match(r"frame (\d+): DIFFERENT: seat (\d+)'s fingerprint differs", line)
        if m:
            first = (int(m.group(1)), int(m.group(2)))
            break
    if first is None:
        say('PASS: all copies identical on every compared frame')
        return
    frame, other = first
    say('FAIL: first difference at frame %d: seat %d differs from the host%s' % (
        frame, other, ' (the host logged it %.1f s into the run)' % found_at if found_at is not None else ''))
    dumps = [{int(m.group(1)): p for p in glob.glob(os.path.join(out, 'seat%d' % s, 'autopsy-f*-seat*.bin'))
              for m in [re.search(r'autopsy-f(\d+)-seat\d+\.bin$', p)] if m} for s in range(seats)]
    shared = sorted(set(dumps[0]) & set(dumps[other]))
    at = [f for f in shared if f >= frame][:1]
    if at:
        say('memory differences at frame %d (rdiff.py, seat 0 vs seat %d):' % (at[0], other))
        for line in run_rdiff(dumps[0][at[0]], dumps[other][at[0]], noise, game_id, syms, 30):
            say('   ', line)
    else:
        say('no memory saved at the same frame by seat 0 and seat %d (seat 0: %s; seat %d: %s)' % (
            other, sorted(dumps[0]) or 'none', other, sorted(dumps[other]) or 'none'))
    for f in [x for x in shared if x not in at]:  # later saves: a repair's frame, MPNET_DUMP_AT
        say('also differing at frame %d (rdiff, leaving out noise):' % f)
        for line in run_rdiff(dumps[0][f], dumps[other][f], noise, game_id, syms, 12)[1:]:
            if 'noise (' not in line and 'framebuffer' not in line:
                say('   ', line)
    shots = sorted(glob.glob(os.path.join(out, 'seat0', 'frames', 't*.png')))
    if shots and found_at is not None:
        k = min(shots, key=lambda p: abs(int(os.path.basename(p)[1:8]) - found_at * 1000))
        say('screenshot near that moment:', k)
    say('full report:', os.path.join(out, 'report.txt'))


if __name__ == '__main__':
    main()
