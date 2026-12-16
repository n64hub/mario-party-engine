"""Lag, measured from the netplay core's timing logs (MPNET_LAG): one log per copy, a line per frame,
"<frame> <asked_us> <played_us> <delay>": when the game's flush handed the core this copy's pads (asked) and when the
core gave back the frame to play (played), on the machine's steady clock, which every copy on one PC shares.

What it reports, per run:
  delay_frames            the input delay: a pad reported at frame t is played at frame t + delay
  stall_ms_per_min        time copies spent in the core beyond STALL_MS a frame (waiting for the others), per minute
                          of play: the worst copy's
  longest_stall_ms        the longest single frame's wait, any copy
  stalled_frames          frames that waited beyond STALL_MS, all copies
  input_to_screen_ms      from a copy handing over its pads at frame t to the last copy playing frame t + delay (the
                          frame that carries them): p50, p95 and max over every copy's every frame. Add the game's
                          own drawing (a frame or two) for what a player sees.
  input_to_screen_frames  the same p50/p95/max in frames of the game's rate (fps)

Written for the engine's player-emulating harness (emu.py, np_test.py).

python -I lag.py [--fps 60] seat0/lag.txt seat1/lag.txt ...
"""
import json
import sys

STALL_MS = 4.0  # a quarter of a 60 Hz frame: below it the core's own work (the fingerprint), not waiting


def load(path):
    """{'frames': {t: (asked_us, played_us, delay)}, 'restarts': n}: the first match only (a restart numbers its
    frames from 0 again)."""
    frames, restarts = {}, 0
    with open(path) as f:
        for line in f:
            if line.startswith('#'):
                continue
            if line.startswith('restart'):
                restarts += 1
                continue
            parts = line.split()
            if len(parts) != 4 or restarts:
                continue
            t, asked, played, delay = (int(p) for p in parts)
            frames[t] = (asked, played, delay)
    return {'frames': frames, 'restarts': restarts}


def _pct(values, p):
    if not values:
        return None
    v = sorted(values)
    return v[min(len(v) - 1, int(round(p / 100.0 * (len(v) - 1))))]


def measure(logs, fps=60.0, upto=None):
    """logs: load() of every copy. upto: only frames below it (the run's own, not the lingering after). fps None:
    the game's own rate, from the host's frames."""
    copies = [{t: v for t, v in log['frames'].items() if upto is None or t < upto} for log in logs]
    out = {'copies': len(copies), 'restarts': max((log['restarts'] for log in logs), default=0)}
    if not copies or not all(copies):
        out['error'] = 'a copy logged no frames'
        return out
    if fps is None:
        ts = sorted(copies[0])
        span = (copies[0][ts[-1]][1] - copies[0][ts[0]][1]) / 1e6
        fps = (len(ts) - 1) / span if span > 0 else 60.0
    out['fps'] = round(fps, 1)
    delays = [v[2] for c in copies for v in c.values()]
    out['delay_frames'] = max(delays)
    worst_rate, longest, stalled = 0.0, 0.0, 0
    for c in copies:
        waits = [(v[1] - v[0]) / 1000.0 for v in c.values()]
        stalls = [w for w in waits if w > STALL_MS]
        stalled += len(stalls)
        longest = max([longest] + waits)
        ts = sorted(c)
        span_min = (c[ts[-1]][1] - c[ts[0]][0]) / 60e6
        if span_min > 0:
            worst_rate = max(worst_rate, sum(stalls) / span_min)
    out['stall_ms_per_min'] = round(worst_rate, 1)
    out['longest_stall_ms'] = round(longest, 1)
    out['stalled_frames'] = stalled
    lat = []
    for c in copies:
        for t, (asked, _, delay) in c.items():
            shown = [o.get(t + delay) for o in copies]
            if all(shown):
                lat.append((max(s[1] for s in shown) - asked) / 1000.0)
    if lat:
        ms = {'p50': _pct(lat, 50), 'p95': _pct(lat, 95), 'max': max(lat)}
        out['input_to_screen_ms'] = {k: round(v, 1) for k, v in ms.items()}
        out['input_to_screen_frames'] = {k: round(v * fps / 1000.0, 2) for k, v in ms.items()}
    return out


def main(argv):
    fps = 60.0
    if '--fps' in argv:
        i = argv.index('--fps')
        fps = float(argv[i + 1])
        argv = argv[:i] + argv[i + 2:]
    if not argv:
        print(__doc__)
        return 2
    print(json.dumps(measure([load(p) for p in argv], fps), indent=2))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
