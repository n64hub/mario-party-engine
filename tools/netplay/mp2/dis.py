"""Disassemble functions by name: python -I dis.py ROM SYMS FUNC [FUNC ...]  (read-only; rabbitizer)

From drwienerful's mario-party-netplay-handover (tools/mp2/dis.py), Copyright (C) 2026 drwienerful,
GPL-3.0-or-later. Adapted: this credit, and the usage printed when arguments are missing.
"""
import os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from callers import load
if len(sys.argv) < 4 or '--help' in sys.argv:
    sys.exit(__doc__)
import rabbitizer
rom = open(sys.argv[1], 'rb').read()
want = set(sys.argv[3:])
for n, r, v, fs in load(sys.argv[2]):
    for fname, fv, fsz in fs:
        if fname in want:
            print('== %s (0x%08X)' % (fname, fv))
            for i in range(0, fsz, 4):
                w = struct.unpack('>I', rom[r + fv - v + i:r + fv - v + i + 4])[0]
                print('  %08X  %s' % (fv + i, rabbitizer.Instruction(w, fv + i).disassemble()))
