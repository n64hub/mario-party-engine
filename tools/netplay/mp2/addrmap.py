"""Line up two copies of the same engine function (MP3 vs MP1/MP2) instruction by instruction and map the memory
addresses each one uses (lui + addiu/lw/sw/... pairs), and the functions each one calls (jal).

python -I addrmap.py ROM_A SYMS_A FUNC_A ROM_B SYMS_B FUNC_B
Prints 'A -> B' per address/call, and how many instructions differ in anything but those numbers.
Read-only: the ROMs are only read.

From drwienerful's mario-party-netplay-handover (tools/mp2/addrmap.py), Copyright (C) 2026 drwienerful,
GPL-3.0-or-later. Adapted: this credit, and the usage printed when arguments are missing.
"""
import re, struct, sys
sys.path.insert(0, __import__("os").path.dirname(__import__("os").path.abspath(__file__)))
from callers import load


def words(rom, secs, name):
    for n, r, v, fs in secs:
        for fname, fv, fsz in fs:
            if fname == name:
                off = r + fv - v
                return fv, [struct.unpack('>I', rom[off + i:off + i + 4])[0] for i in range(0, fsz, 4)]
    sys.exit('not found: ' + name)


def refs(ws, base):
    """Per instruction index: ('addr', value) for a lo-part using a lui'd register, ('call', target) for jal."""
    hi = {}
    out = {}
    for i, w in enumerate(ws):
        op = w >> 26
        rs, rt, imm = (w >> 21) & 31, (w >> 16) & 31, w & 0xFFFF
        simm = imm - 0x10000 if imm & 0x8000 else imm
        if op == 0x0F:  # lui
            hi[rt] = imm << 16
            continue
        if op == 0x03:  # jal
            out[i] = ('call', ((base + i * 4) & 0xF0000000) | ((w & 0x3FFFFFF) << 2))
            continue
        if rs in hi and op in (0x09, 0x20, 0x21, 0x23, 0x24, 0x25, 0x28, 0x29, 0x2B, 0x31, 0x39):
            out[i] = ('addr', (hi[rs] + simm) & 0xFFFFFFFF)
        if op not in (0x2B, 0x28, 0x29, 0x39) and rt in hi and op != 0:
            hi.pop(rt, None)  # rt overwritten
    return out


def mask(w):
    op = w >> 26
    if op in (0x0F, 0x09, 0x20, 0x21, 0x23, 0x24, 0x25, 0x28, 0x29, 0x2B, 0x31, 0x39):
        return w & 0xFFFF0000
    if op == 0x03:
        return w & 0xFC000000
    return w


def main():
    if len(sys.argv) < 7 or '--help' in sys.argv:
        sys.exit(__doc__)
    ra, sa, fa, rb, sb, fb = sys.argv[1:7]
    va, wa = words(open(ra, 'rb').read(), load(sa), fa)
    vb, wb = words(open(rb, 'rb').read(), load(sb), fb)
    if len(wa) != len(wb):
        print('sizes differ: %d vs %d instructions' % (len(wa), len(wb)))
    diff = sum(1 for x, y in zip(wa, wb) if mask(x) != mask(y))
    print('%s vs %s: %d instructions, %d differ beyond addresses' % (fa, fb, min(len(wa), len(wb)), diff))
    A, B = refs(wa, va), refs(wb, vb)
    seen = {}
    for i in sorted(A):
        if i in B and A[i][0] == B[i][0]:
            k = (A[i][0], A[i][1])
            if k in seen and seen[k] != B[i][1]:
                print('  CONFLICT %s 0x%08X -> 0x%08X / 0x%08X' % (k[0], k[1], seen[k], B[i][1]))
            seen[k] = B[i][1]
    for (kind, a), b in sorted(seen.items()):
        print('  %-4s 0x%08X -> 0x%08X' % (kind, a, b))


if __name__ == '__main__':
    main()
