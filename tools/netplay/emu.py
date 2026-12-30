"""Emulated players over an emulated bad network, against the engine's netplay core, with no game and no GPU: the
harness's part that runs in engine CI on every pull request. Each player is a netplay_emu process (the core and a
made-up game, src/netplay/test/emu_player.cpp, set up by MPNET_* as a game is), fed pads from a script, a recording
or seeded random input; every guest reaches the host through its own link of relay.py, the network emulator, and in
a match of 3-4 every two guests have a link of their own too (the later seat is its sender, the earlier one its target,
with the profile's conditions; a seat's outage downs its pair links too, and its router sits on the ones it sends on).
A run ends PASS or FAIL: it fails when a copy did not play every frame, the copies went out of step (the host found a
difference, a copy restarted, or the recordings differ), a guest's straight link to another didn't open, or lag went
past the limits (lag_limits.json). A failure names the first differing frame and the 32 KB buckets that differ, from
the copies' memory at that frame.

python -I emu.py --emu PATH [--seats 2] [--profile bad] [--seed 1] [--frames 900] [--fps 60] [--delay D]
                 [--pads SEAT:SPEC] [--outage SEAT:A-B] [--nat SEAT:SECS] [--no-link A-B] [--break-at F]
                 [--hitch SEAT:MS-FRAMES]
                 [--limits FILE] [--no-limits] [--out DIR] [--keep]
python -I emu.py --emu PATH --suite ci|lag [--jobs N] [--tries N] [--table] [--out DIR] [--keep]

--emu PATH: netplay_emu, or the build folder that holds it (cmake -S src/netplay -B build/netplay).
--seats N: players, 2 to 4; seat 0 hosts. --profile: relay.py's conditions on every guest's link, both ways
(relay.py lists them: clean, lan, home, rtt30-rtt200, jitter5-jitter50, loss1, loss5, good, bad, awful). --seed: the
network's random draws, so a failed run's network can be played again.
--frames N: frames every copy must play, at --fps. --delay D: every player's least input delay
(default: Auto, the core's least that does not stall).
--pads SEAT:SPEC: that seat's pads (MPNET_PADS: random:SEED[:HOLD], script:FILE, record:FILE[@PORT]; default
random:<1000 + seat>). --outage SEAT:A-B: that guest's link carries nothing from A to B seconds (the player drops and
comes back). --nat SEAT:SECS: that guest is behind a router whose mapping goes after SECS quiet seconds (with an
outage longer than it, the player comes back from a new port). --no-link A-B: guests A and B get no link of their
own (their reports go through the host: the fallback). --break-at F: seat 1 changes a byte at frame F (the checker's
own test: the run must FAIL there). --hitch SEAT:MS-FRAMES: that player's PC stops for MS every FRAMES frames; the
run is held to the profile's limit on the delay (the hitches must not cost a long one), not on the stalls.
--limits FILE: lag limits per profile (default lag_limits.json beside this file); --no-limits: report lag only.
A run with an outage, or a pair with no link, is held to the sync checks only: its stall is the outage, its delay
the long way round.
A busy machine: while a run plays, a thread sleeps 1 ms at a time and notes how late it wakes (Probe below; the
core waits by sleeping, so its own hitches leave the probe on time). A run whose lag alone went over the limits while
the probe found the machine busy is played again, up to --tries N in all (default 3); lag over the limits on a quiet
machine, or in every try, fails, and so does any sync failure. The summary's "machine late" is the probe's lateness.
--suite ci: the set engine CI runs (SUITES below), a table of every run; exit 1 when any fails. --suite lag: every
lag profile at 2, 3 and 4 players (the lag table in docs/netplay.md). --jobs N: N runs at once (each run takes its
own ports and a core or so per player). --table: the runs as the docs' lag table, in markdown.
--out DIR: where each run's folder goes (default: a new one in the system's temp folder, deleted after a pass
unless --keep). Per seat: the core's log, the recording, the lag log, the copy's results, and any RDRAM dumps.

Written for the engine (no part of it is from another project).
"""
import json
import os
import random
import shutil
import socket
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import lag  # noqa: E402
import np_record  # noqa: E402
import relay  # noqa: E402

BUCKET = 32 * 1024
NOISE = (0x8000, 0x8400)  # netplay_emu's own noise range

# The CI set: every player count, the bad network the done-when names, a drop and a router, and the worst profile.
SUITES = {
    'ci': [
        dict(name='2p clean', seats=2, profile='clean'),
        dict(name='2p bad', seats=2, profile='bad'),
        dict(name='3p bad', seats=3, profile='bad'),
        dict(name='4p bad', seats=4, profile='bad'),
        dict(name='4p bad, drop and router', seats=4, profile='bad', outage={2: (9.0, 12.0), 3: (14.0, 17.0)},
             nat={3: 2.0}),
        dict(name='4p bad, 1-2 via the host', seats=4, profile='bad', no_link=[(1, 2)]),
        dict(name='2p awful', seats=2, profile='awful'),
        dict(name='2p home, a PC that hitches', seats=2, profile='home', fps=30.0, frames=1800, hitch={1: (300, 220)}),
        dict(name='2p checker', seats=2, profile='good', break_at=300, expect_fail=True),
    ],
    # The lag table (docs/netplay.md): every profile at 2, 3 and 4 players, 30 s each. --table prints it.
    'lag': [dict(seats=n, profile=p, frames=1800) for p in ('lan', 'home', 'rtt30', 'rtt60', 'rtt120', 'rtt200', 'jitter5',
                                                             'jitter20', 'jitter50', 'loss1', 'loss5', 'bad', 'awful')
            for n in (2, 3, 4)],
}


def opt(args, name, default=None):
    return args[args.index(name) + 1] if name in args and args.index(name) + 1 < len(args) else default


def per_seat(args, flag):
    return [(int(args[i + 1].split(':', 1)[0]), args[i + 1].split(':', 1)[1]) for i in range(len(args) - 1)
            if args[i] == flag and ':' in args[i + 1]]


def find_emu(path):
    if os.path.isfile(path):
        return os.path.abspath(path)
    for sub in ('', 'Release', 'RelWithDebInfo', 'Debug'):
        for name in ('netplay_emu.exe', 'netplay_emu'):
            p = os.path.join(path, sub, name)
            if os.path.isfile(p):
                return os.path.abspath(p)
    raise SystemExit('emu.py: no netplay_emu in %s (build it: cmake -S src/netplay -B build/netplay)' % path)


def free_udp_port():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(('127.0.0.1', 0))
    port = s.getsockname()[1]
    s.close()
    return port


def differing_buckets(a, b):
    """The 32 KB buckets two RDRAM dumps differ in, outside netplay_emu's noise range."""
    out = []
    for i in range(0, min(len(a), len(b)), BUCKET):
        x, y = bytearray(a[i:i + BUCKET]), bytearray(b[i:i + BUCKET])
        lo, hi = max(NOISE[0], i) - i, min(NOISE[1], i + BUCKET) - i
        if lo < hi:
            x[lo:hi] = y[lo:hi] = bytes(hi - lo)
        if x != y:
            out.append(i // BUCKET)
    return out


def first_difference(run_dir, seats, frames):
    """The first frame the copies' recordings differ in (inputs or fingerprint), or None."""
    recs = []
    for s in range(seats):
        try:
            recs.append(np_record.load(os.path.join(run_dir, 'seat%d' % s, 'inputs.rec'))['matches'][0])
        except (OSError, ValueError, IndexError):
            return 0
    for f in range(frames):
        rows = [r[f] if f < len(r) else None for r in recs]
        if any(r is None for r in rows):
            return f if any(r is not None for r in rows) else None
        if any(r != rows[0] for r in rows[1:]):
            return f
    return None


def autopsy(run_dir, seats):
    """Lines naming the first dumps' frame and the buckets each guest's memory differs from the host's in."""
    lines = []
    dumps = {}
    for s in range(seats):
        d = os.path.join(run_dir, 'seat%d' % s)
        for name in sorted(os.listdir(d)) if os.path.isdir(d) else []:
            if name.startswith('autopsy-f') and name.endswith('.bin'):
                frame = int(name[len('autopsy-f'):].split('-')[0])
                dumps.setdefault(frame, {})[s] = os.path.join(d, name)
    if not dumps:
        return ['no RDRAM dumps were written']
    frame = min(dumps)
    host = dumps[frame].get(0)
    for s, path in sorted(dumps[frame].items()):
        if s == 0 or not host:
            continue
        b = differing_buckets(open(host, 'rb').read(), open(path, 'rb').read())
        lines.append('frame %d: seat %d differs from the host in bucket%s %s (32 KB each; %s)' % (
            frame, s, '' if len(b) == 1 else 's', ', '.join('%d (0x%06X)' % (x, x * BUCKET) for x in b[:12]) or
            'none outside the noise', os.path.relpath(path, run_dir)))
    return lines


def host_log_lines(run_dir, words=('DIFFERENT', 'repair', 'restart', 'ended', 'gave up')):
    p = os.path.join(run_dir, 'seat0', 'netplay-seat0.txt')
    if not os.path.exists(p):
        return []
    return [line.rstrip() for line in open(p, errors='replace') if any(w in line for w in words)][:12]


class Probe:
    """How busy the machine is during a run, apart from the core: a thread that sleeps 1 ms at a time and notes how
    late it wakes. The copies' core waits by sleeping too, so a hitch the core makes leaves the probe on time; a probe
    that wakes late says the machine had no CPU to spare (other programs, a shared CI runner), and then the run's lag
    is the machine's as much as the core's. On a quiet machine the probe wakes within a millisecond or two."""
    LATE_MS = 4.0  # lateness below this is a sleep's own slack (lag.py's STALL_MS)
    BUSY_MS_PER_MIN = 300.0  # late wakes adding up to more than this per minute: a busy machine
    BUSY_LONGEST_MS = 50.0  # or one wake this late: the machine stopped (every copy stops with it)

    def __init__(self):
        import threading
        self.late = []
        self.start = self.end = 0.0
        self._stop = threading.Event()
        self._thread = threading.Thread(target=self._loop, name='busy-probe', daemon=True)

    def __enter__(self):
        self.start = time.perf_counter()
        self._thread.start()
        return self

    def __exit__(self, *exc):
        self._stop.set()
        self._thread.join()
        self.end = time.perf_counter()

    def _loop(self):
        while not self._stop.is_set():
            t0 = time.perf_counter()
            time.sleep(0.001)
            late = (time.perf_counter() - t0) * 1000.0 - 1.0
            if late > self.LATE_MS:
                self.late.append(late)

    def stats(self):
        minutes = max(1e-6, (self.end - self.start) / 60.0)
        late_per_min = round(sum(self.late) / minutes, 1)
        longest = round(max(self.late, default=0.0), 1)
        return {'late_wakes': len(self.late), 'late_ms_per_min': late_per_min, 'longest_late_ms': longest,
                'busy': late_per_min > self.BUSY_MS_PER_MIN or longest > self.BUSY_LONGEST_MS}


def busy_text(m):
    return 'the machine was busy (a 1 ms sleep woke late by %s ms a minute, at worst %s ms)' % (
        m['late_ms_per_min'], m['longest_late_ms'])


def check_limits(lags, limits, profile, held, keys=None):
    """The limits this run's lag went past, as lines (KEYS: only these)."""
    lim = {k: v for k, v in limits.get(profile, {}).items() if keys is None or k in keys} if held else {}
    bad = []
    its = lags.get('input_to_screen_ms', {})
    for key, value in (('delay_frames', lags.get('delay_frames')),
                       ('stall_ms_per_min', lags.get('stall_ms_per_min')),
                       ('longest_stall_ms', lags.get('longest_stall_ms')),
                       ('input_to_screen_p95_ms', its.get('p95'))):
        if key in lim and value is not None and value > lim[key]:
            bad.append('lag: %s %s is over the %s limit of %s' % (key, value, profile, lim[key]))
    return bad


def run(emu, out_root, seats=2, profile='clean', seed=1, frames=900, fps=60.0, delay=None, pads=None, outage=None,
        nat=None, no_link=None, break_at=None, hitch=None, limits=None, name=None, expect_fail=False, **_):
    pads, outage, nat, hitch = pads or {}, outage or {}, nat or {}, hitch or {}
    unlinked = {tuple(sorted(p)) for p in no_link or []}
    name = name or '%dp %s' % (seats, profile)
    run_dir = tempfile.mkdtemp(prefix='emu-%dp-%s-' % (seats, profile), dir=out_root)
    cond = relay.PROFILES[profile]
    host_port = free_udp_port()
    guest_port = {s: free_udp_port() for s in range(1, seats)}
    links = [relay.Link(name='seat%d' % s, target=('127.0.0.1', host_port), to_target=cond,
                        outages=[outage[s]] if s in outage else [], nat_timeout=nat.get(s)) for s in range(1, seats)]
    pairs = [(a, b) for a in range(1, seats) for b in range(a + 1, seats) if (a, b) not in unlinked]
    links += [relay.Link(name='pair%d-%d' % (a, b), target=('127.0.0.1', guest_port[a]), to_target=cond,
                         outages=[outage[s] for s in (a, b) if s in outage], nat_timeout=nat.get(b))
              for a, b in pairs]
    key = str(random.getrandbits(48))
    procs = []
    result = {'name': name, 'seats': seats, 'profile': profile, 'seed': seed, 'frames': frames, 'dir': run_dir}
    with relay.Relay(links, seed=seed) as net, Probe() as probe:
        for s in range(seats):
            d = os.path.join(run_dir, 'seat%d' % s)
            os.makedirs(d)
            env = dict(os.environ, MPNET_KEY=key, MPNET_LOG=d, MPNET_RECORD=os.path.join(d, 'inputs.rec'),
                       MPNET_LAG=os.path.join(d, 'lag.txt'), MPNET_SNAPS='8', MPNET_GIVE_UP='30')
            for k in ('MPNET_HOST', 'MPNET_JOIN', 'MPNET_REPLAY', 'MPNET_PADS', 'MPNET_DELAY', 'MPNET_BREAK_AT',
                      'MPNET_PORT', 'MPNET_PEER_VIA'):
                env.pop(k, None)
            if s == 0:
                env.update(MPNET_HOST=str(host_port), MPNET_SEATS=str(seats))
            else:
                env.update(MPNET_JOIN='127.0.0.1:%d' % net.port('seat%d' % s), MPNET_SEAT=str(s),
                           MPNET_PORT=str(guest_port[s]),
                           MPNET_PEER_VIA=','.join('%d=127.0.0.1:%d' % (a, net.port('pair%d-%d' % (a, b)))
                                                   for a, b in pairs if b == s))
            if delay is not None:
                env['MPNET_DELAY'] = str(delay)
            if s in pads:
                env['MPNET_PADS'] = pads[s]
            if break_at is not None and s == 1:
                env['MPNET_BREAK_AT'] = str(break_at)
            stops = ['--hitch-ms', str(hitch[s][0]), '--hitch-every', str(hitch[s][1])] if s in hitch else []
            procs.append(subprocess.Popen([emu, '--frames', str(frames), '--fps', str(fps)] + stops, env=env,
                                          stdout=subprocess.PIPE, stderr=open(os.path.join(d, 'stderr.txt'), 'w'),
                                          text=True))
        timeout = frames / fps * 3 + 90 + sum(b - a for a, b in outage.values())
        copies = []
        for s, p in enumerate(procs):
            try:
                text, _ = p.communicate(timeout=max(5, timeout - (time.monotonic() - net._start)))
            except subprocess.TimeoutExpired:
                p.kill()
                text, _ = p.communicate()
            line = (text or '').strip().splitlines()[-1:] or ['{}']
            try:
                copies.append(json.loads(line[0]))
            except ValueError:
                copies.append({})
            copies[-1]['exit'] = p.returncode
        result['network'] = net.stats()
    fails = []
    for s, c in enumerate(copies):
        if c.get('played') != frames:
            fails.append('seat %d played %s of %d frames%s' % (s, c.get('played', 0), frames,
                                                               ': ' + c['ended'] if c.get('ended') else ''))
        if c.get('restarts'):
            fails.append('seat %d restarted %d times' % (s, c['restarts']))
        # every guest's straight link to every other it has a pair link with opened (bits by seat)
        want = sorted(b if a == s else a for a, b in pairs if s in (a, b))
        got = sorted(k for k in range(seats) if int(c.get('linked') or 0) >> k & 1)
        if s and c.get('played') == frames and got != want:
            fails.append('seat %d linked straight to seats %s, not %s' % (s, got or 'none', want))
    host = copies[0] if copies else {}
    if host.get('mismatches'):
        fails.append('the host found %d differing frames, the first %s (%d repairs, %d held)' % (
            host['mismatches'], host.get('first_difference'), host.get('repairs', 0), host.get('repairs_ok', 0)))
    first = first_difference(run_dir, seats, frames)
    if first is not None:
        fails.append('the recordings differ from frame %d' % first)
    if fails and (host.get('mismatches') or first is not None):
        fails += autopsy(run_dir, seats) + ['host log: ' + line for line in host_log_lines(run_dir)]
    try:
        lags = lag.measure([lag.load(os.path.join(run_dir, 'seat%d' % s, 'lag.txt')) for s in range(seats)], fps,
                           upto=frames)
    except OSError as e:
        lags = {'error': str(e)}
    result['lag'] = lags
    result['copies'] = copies
    result['machine'] = probe.stats()
    result['sync_ok'] = not fails
    if limits is not None and not expect_fail:
        fails += check_limits(lags, limits, profile, held=not outage and not unlinked,
                              keys=('delay_frames',) if hitch else None)
    result['problems'] = fails
    if expect_fail:  # the checker's own test: it must find the planted byte at its very frame
        result['pass'] = host.get('first_difference') == break_at
        if not result['pass']:
            fails.append('the planted difference at frame %s was not found there (the host: %s)' % (
                break_at, host.get('first_difference')))
    else:
        result['pass'] = not fails
    json.dump(result, open(os.path.join(run_dir, 'result.json'), 'w'), indent=2)
    return result


def judged(emu, out_root, limits=None, tries=3, keep=False, **p):
    """A run, played again when only its lag failed and the probe found the machine busy (up to TRIES in all): lag
    over the limits on a quiet machine fails at once, out of step fails at once, and lag over the limits in every try
    on a busy machine still fails, saying so. Earlier tries' lines go in the run's notes."""
    notes = []
    for n in range(1, tries + 1):
        r = run(emu, out_root, limits=limits, **p)
        r['tries'] = n
        r['notes'] = notes
        m = r['machine']
        if r['pass'] or not r['sync_ok'] or not m['busy'] or p.get('expect_fail'):
            if notes:
                notes.append('try %d: %s' % (n, 'passed' if r['pass'] else '; '.join(r['problems'])))
            return r
        notes.append('try %d: %s; %s' % (n, '; '.join(r['problems']), busy_text(m)))
        if n < tries:
            if not keep:
                shutil.rmtree(r['dir'], ignore_errors=True)
    r['problems'].append('lag went over the limits in all %d tries, each on a busy machine: run it again on a quiet '
                         'one before blaming the core' % tries)
    return r


def summary_line(r):
    lg = r.get('lag', {})
    its = lg.get('input_to_screen_ms', {})
    cw = lg.get('core_wait_ms', {})
    return ('%-4s %-26s delay %-3s stall %7s ms/min, longest %6s ms, input->screen p50 %5s p95 %5s ms, '
            'in the core p95 %5s ms, machine late %6s ms/min') % (
        'PASS' if r['pass'] else 'FAIL', r['name'], lg.get('delay_frames', '-'), lg.get('stall_ms_per_min', '-'),
        lg.get('longest_stall_ms', '-'), its.get('p50', '-'), its.get('p95', '-'), cw.get('p95', '-'),
        r.get('machine', {}).get('late_ms_per_min', '-'))


def main(args):
    if '--emu' not in args:
        print(__doc__)
        return 2
    emu = find_emu(opt(args, '--emu'))
    limits = None
    if '--no-limits' not in args:
        limits = json.load(open(opt(args, '--limits', os.path.join(HERE, 'lag_limits.json'))))['profiles']
    out = opt(args, '--out') or tempfile.mkdtemp(prefix='emu-runs-')
    os.makedirs(out, exist_ok=True)
    keep = '--keep' in args or bool(opt(args, '--out'))
    if '--suite' in args:
        plan = SUITES[opt(args, '--suite')]
    else:
        def ranges(flag):
            return {s: tuple(float(x) for x in v.split('-', 1)) for s, v in per_seat(args, flag)}
        plan = [dict(seats=int(opt(args, '--seats', '2')), profile=opt(args, '--profile', 'clean'),
                     seed=int(opt(args, '--seed', '1')), frames=int(opt(args, '--frames', '900')),
                     fps=float(opt(args, '--fps', '60')),
                     delay=int(opt(args, '--delay')) if opt(args, '--delay') else None,
                     pads=dict(per_seat(args, '--pads')), outage=ranges('--outage'),
                     nat={s: float(v) for s, v in per_seat(args, '--nat')},
                     no_link=[tuple(int(x) for x in args[i + 1].split('-', 1)) for i in range(len(args) - 1)
                              if args[i] == '--no-link'],
                     break_at=int(opt(args, '--break-at')) if opt(args, '--break-at') else None,
                     hitch={s: tuple(int(x) for x in v.split('-', 1)) for s, v in per_seat(args, '--hitch')})]
    jobs = int(opt(args, '--jobs', '1'))
    tries = int(opt(args, '--tries', '3'))
    if jobs > 1:  # runs side by side, each in a process of its own (the relay's threads would share one interpreter)
        import multiprocessing
        with multiprocessing.Pool(jobs) as pool:
            results = list(_report(pool.imap(_run_one, [(emu, out, limits, tries, keep, p) for p in plan]), keep))
    else:
        results = list(_report((judged(emu, out, limits=limits, tries=tries, keep=keep, **p) for p in plan), keep))
    json.dump(results, open(os.path.join(out, 'report.json'), 'w'), indent=2)
    if '--table' in args:
        print(table(results))
    failed = sum(not r['pass'] for r in results)
    print('%d of %d runs passed; report: %s' % (len(results) - failed, len(results), os.path.join(out, 'report.json')))
    return 1 if failed else 0


def _run_one(job):
    emu, out, limits, tries, keep, p = job
    return judged(emu, out, limits=limits, tries=tries, keep=keep, **p)


def _report(results, keep):
    for r in results:
        print(summary_line(r), flush=True)
        for line in r.get('notes', []):
            print('     ' + line, flush=True)
        for line in r['problems']:
            print('     ' + line, flush=True)
        if r['pass'] and not keep:
            shutil.rmtree(r['dir'], ignore_errors=True)
        elif not r['pass']:
            print('     run folder: %s' % r['dir'], flush=True)
        yield r


def table(results):
    """The runs as docs/netplay.md's lag table (markdown)."""
    rows = ['| Network | Players | Delay (frames) | Stall ms/min | Longest stall ms | Input to screen p50 / p95 ms |',
            '| --- | --- | --- | --- | --- | --- |']
    for r in results:
        lg = r.get('lag', {})
        its = lg.get('input_to_screen_ms', {})
        d = lg.get('delay', {})
        delay = '%s-%s' % (d['min'], d['max']) if d.get('min') != d.get('max') else lg.get('delay_frames', '-')
        rows.append('| %s | %d | %s | %s | %s | %s / %s |' % (
            r['profile'], r['seats'], delay, lg.get('stall_ms_per_min', '-'), lg.get('longest_stall_ms', '-'),
            its.get('p50', '-'), its.get('p95', '-')))
    return '\n'.join(rows)


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
