"""Print the instructions that differ (beyond addresses) between two copies of a function. Same args as addrmap.py.

From drwienerful's mario-party-netplay-handover (tools/mp2/insdiff.py), Copyright (C) 2026 drwienerful,
GPL-3.0-or-later. Adapted: this credit, and the usage printed when arguments are missing.
"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from callers import load
from addrmap import words, mask
if len(sys.argv) < 7 or '--help' in sys.argv:
    sys.exit(__doc__)
import rabbitizer
ra, sa, fa, rb, sb, fb = sys.argv[1:7]
va, wa = words(open(ra, 'rb').read(), load(sa), fa)
vb, wb = words(open(rb, 'rb').read(), load(sb), fb)
for i, (x, y) in enumerate(zip(wa, wb)):
    if mask(x) != mask(y):
        print('+0x%03X  %-40s | %s' % (i * 4, rabbitizer.Instruction(x, va + i * 4).disassemble(),
                                     rabbitizer.Instruction(y, vb + i * 4).disassemble()))
