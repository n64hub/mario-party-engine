"""Find another game's copy ("twin") of an MP3 function: the same instructions, other addresses.

python -I findtwin.py MP3_ROM MP3_SYMS OTHER_ROM OTHER_SYMS FUNC [FUNC ...] [--near N]
For each MP3 function, every function in the other game is scored by how many instructions match once addresses,
jump targets and call targets are masked out (sizes may differ a little: compared up to the shorter). The best few
are printed with their score. --near N: also list candidates scoring >= N% (default: only the top 3).
Read-only: the ROMs are only read.

From drwienerful's mario-party-netplay-handover (tools/mp2/findtwin.py), Copyright (C) 2026 drwienerful,
GPL-3.0-or-later. Adapted: this credit, and the usage printed when arguments are missing.
"""
import os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from callers import load


def mask(w):
    op = w >> 26
    if op in (0x0F, 0x09, 0x20, 0x21, 0x23, 0x24, 0x25, 0x28, 0x29, 0x2B, 0x31, 0x39, 0x35, 0x3D):
        return w & 0xFFFF0000  # lui / addiu / loads / stores: the number part is an address piece
    if op in (0x02, 0x03):     # j / jal
        return w & 0xFC000000
    return w


def funcs(rom, secs):
    out = []
    for n, r, v, fs in secs:
        for fname, fv, fsz in fs:
            off = r + fv - v
            if off < 0 or off + fsz > len(rom):
                continue
            out.append((n, fname, fv, [mask(struct.unpack('>I', rom[off + i:off + i + 4])[0]) for i in range(0, fsz, 4)]))
    return out


def main():
    if len(sys.argv) < 6 or '--help' in sys.argv:
        sys.exit(__doc__)
    a = [x for x in sys.argv[1:] if not x.startswith('--')]
    near = int(sys.argv[sys.argv.index('--near') + 1]) if '--near' in sys.argv else None
    if near is not None:
        a.remove(str(near))
    r3, s3, r2, s2 = a[:4]
    f3 = {f[1]: f for f in funcs(open(r3, 'rb').read(), load(s3))}
    f2 = funcs(open(r2, 'rb').read(), load(s2))
    for name in a[4:]:
        if name not in f3:
            print('== %s: not in MP3 symbols' % name)
            continue
        ws = f3[name][3]
        scored = []
        for sec, fname, fv, w2 in f2:
            if abs(len(w2) - len(ws)) > max(2, len(ws) // 10):
                continue
            n = min(len(ws), len(w2))
            same = sum(1 for i in range(n) if ws[i] == w2[i])
            scored.append((100.0 * same / max(len(ws), len(w2)), sec, fname, fv, len(w2)))
        scored.sort(reverse=True)
        print('== %s (%d instructions)' % (name, len(ws)))
        for s, sec, fname, fv, ln in scored[:3] + [x for x in scored[3:] if near is not None and x[0] >= near]:
            print('   %5.1f%%  %s:%s (0x%08X, %d instructions)' % (s, sec, fname, fv, ln))


if __name__ == '__main__':
    main()
