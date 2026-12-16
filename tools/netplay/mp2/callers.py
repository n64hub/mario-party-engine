"""Which functions call a function (MIPS jal), in any Mario Party recomp ROM + its syms file.

python -I callers.py ROM SYMS NAME_OR_ADDR [...]   -> 'section:function (vram)' per caller
Read-only: the ROM is only read, nothing from it is written anywhere.

From drwienerful's mario-party-netplay-handover (tools/mp2/callers.py), Copyright (C) 2026 drwienerful,
GPL-3.0-or-later. Adapted: this credit, and the usage printed when arguments are missing.
"""
import re, struct, sys


def load(syms_path):
    secs = []
    for s in open(syms_path).read().split('[[section]]')[1:]:
        n = re.search(r'name = "([^"]*)"', s).group(1)
        r = re.search(r'rom = (\S+)', s)
        if not r:
            continue
        funcs = [(m.group(1), int(m.group(2), 16), int(m.group(3), 16)) for m in
                 re.finditer(r'name = "([^"]+)", vram = (0x[0-9A-Fa-f]+), size = (0x[0-9A-Fa-f]+)', s)]
        secs.append((n, int(r.group(1), 0), int(re.search(r'vram = (\S+)', s).group(1), 0), funcs))
    return secs


def main():
    if len(sys.argv) < 4 or '--help' in sys.argv:
        sys.exit(__doc__)
    rom = open(sys.argv[1], 'rb').read()
    secs = load(sys.argv[2])
    byname = {f[0]: f[1] for _, _, _, fs in secs for f in fs}
    for t in sys.argv[3:]:
        target = int(t, 0) if t.startswith('0x') else byname[t]
        print('== callers of %s (0x%08X)' % (t, target))
        want = 0x0C000000 | ((target >> 2) & 0x3FFFFFF)
        for n, r, v, fs in secs:
            for fname, fv, fsz in fs:
                for va in range(fv, fv + fsz, 4):
                    off = r + va - v
                    if off + 4 > len(rom):
                        break
                    if struct.unpack('>I', rom[off:off + 4])[0] == want:
                        print('  %s:%s (0x%08X, size 0x%X) at 0x%08X' % (n, fname, fv, fsz, va))


if __name__ == '__main__':
    main()
