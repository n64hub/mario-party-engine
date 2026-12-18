"""Compare two RDRAM files (the netplay core's autopsy-f<frame>-seat<n>.bin) and say what each differing spot is.

python -I rdiff.py A.bin B.bin [--noise FILE] [--game-id ID] [--syms FILE] [--heaps NAME=0xPTR,...]
                   [--framebufs 0xPTR[:N[:BYTES]]] [--top N] [--gap BYTES]

RDRAM files are in the recomp's layout (32-bit words in host order: byte a is at (a - 0x80000000) ^ 3). The core
writes them raw, 8 MB, when the host finds the first difference (every copy), at a repair's frame, and at
MPNET_DUMP_AT.
Differing bytes are merged into ranges (closer than --gap, default 16), biggest first, and each range is named:
- noise: inside a range of the noise list (MPNET_NOISE's file), with its reason
- framebuffer N: one of the game's screen buffers (--framebufs: where the pointers are, how many, and each one's
  size; default 3 of 320x240x2)
- heap block: the heap block holding it (block start, size, offset), for each --heaps NAME=0xPTR (where the heap's
  first block pointer is)
- a data symbol: the nearest name in --syms (a <game>.datasyms.toml) at or below it (+offset), when within 0x400
Then a few differing words, A vs B, so you can see what kind of value it is (counter, pointer, float...).
--game-id fills in the heaps and screen buffers of the games it knows (Mario Party 1, 2 and 3: ids that start with
marioparty, marioparty2 or marioparty3, or mp1, mp2, mp3). The game's own noise (its built-in list, and lists it
makes each frame) isn't in the file: a range of it shows as not noise here.

From drwienerful's mario-party-netplay-handover (tools/rdiff.py), Copyright (C) 2026 drwienerful,
GPL-3.0-or-later. Adapted: the game is an argument (his was MP3's addresses and symbol file), and the noise list is
read in the core's format (the reason after the addresses; his "# reason" lists still read).
"""
import bisect
import re
import struct
import sys

KSEG0 = 0x80000000
# Per game: heaps (name -> address of the pointer to its first block), screen buffer pointers, their count and size.
PRESETS = {
    'mp3': {'heaps': {'perm': 0x800B1A10, 'temp': 0x800B1A20}, 'framebufs': (0x800A1240, 3, 320 * 240 * 2)},
    'mp2': {'heaps': {'perm': 0x800DEFD0, 'temp': 0x800DEFE0}, 'framebufs': None},
    'mp1': {'heaps': {}, 'framebufs': None},
}


def preset_for(game_id):
    g = (game_id or '').lower()
    for key, starts in (('mp3', ('marioparty3', 'mp3')), ('mp2', ('marioparty2', 'mp2')),
                        ('mp1', ('marioparty.', 'mp1'))):
        if g.startswith(starts):
            return PRESETS[key]
    return {'heaps': {}, 'framebufs': None}


class Rdram:
    def __init__(self, path):
        self.b = open(path, 'rb').read()

    def ok(self, a):
        return KSEG0 <= a < KSEG0 + len(self.b) - 16

    def w(self, a):
        return struct.unpack_from('<I', self.b, (a - KSEG0) & ~3)[0]

    def byte(self, a):
        return self.b[(a - KSEG0) ^ 3]


def load_syms(path):
    syms = []
    if path:
        for m in re.finditer(r'name = "([^"]+)", vram = (0x[0-9A-Fa-f]+)', open(path).read()):
            if '.NON_MATCHING' not in m.group(1):
                syms.append((int(m.group(2), 16), m.group(1)))
    syms.sort()
    return syms


def address(text):
    v = int(text, 16)
    return v if v >= KSEG0 else v + KSEG0  # the core takes KSEG0 addresses or offsets


def load_noise(path):
    """(start, end, reason) per line: "0xSTART 0xEND [when=N] reason", '#' to the end of a line a comment."""
    out = []
    if path:
        for line in open(path):
            body, _, comment = line.partition('#')
            parts = body.split()
            if len(parts) < 2:
                continue
            when = [p for p in parts[2:] if p.startswith('when=')]
            reason = ' '.join(p for p in parts[2:] if not p.startswith('when=')) or comment.strip()
            if when:
                # "when=N" ranges are noise only while bit N of the game's noise mask is set (the core knows; a dump
                # doesn't): say so.
                reason = 'only while noise bit %s is set: %s' % (when[0][5:], reason)
            out.append((address(parts[0]) & ~3, (address(parts[1]) + 3) & ~3, reason))  # whole words, like the core
    return out


def heap_blocks(r, heaps):
    blocks = []
    for name, ptr in heaps.items():
        head = r.w(ptr)
        cur, n = head, 0
        while r.ok(cur) and n < 20000:
            size, nxt = r.w(cur), r.w(cur + 12)
            blocks.append((cur, size, name, r.byte(cur + 5)))
            cur, n = nxt, n + 1
            if cur == head:
                break
    blocks.sort()
    return blocks


def ranges(a, b, gap, noise=()):
    # A range never mixes noise and non-noise words, so a real difference next to a noise one is not hidden.
    def is_noise(addr):
        return any(lo <= addr < hi for lo, hi, _ in noise)
    out = []
    n = min(len(a.b), len(b.b))
    # Compare 4 KB pages first (fast), then bytes inside differing pages.
    for page in range(0, n, 0x1000):
        if a.b[page:page + 0x1000] == b.b[page:page + 0x1000]:
            continue
        for i in range(page, min(page + 0x1000, n), 4):
            if a.b[i:i + 4] != b.b[i:i + 4]:
                addr = KSEG0 + i
                nz = is_noise(addr)
                if out and addr - out[-1][1] <= gap and out[-1][2] == nz:
                    out[-1][1] = addr + 4
                else:
                    out.append([addr, addr + 4, nz])
    return [(lo, hi) for lo, hi, _ in out]


def describe(lo, hi, syms, noise, fbs, fb_size, blocks):
    names = []
    for nlo, nhi, why in noise:
        if nlo <= lo < nhi:
            names.append('noise (%s)' % why)
    for k, fb in enumerate(fbs):
        if fb <= lo < fb + fb_size:
            names.append('framebuffer %d' % k)
    i = bisect.bisect_right(blocks, (lo, 0xFFFFFFFF)) - 1
    if i >= 0:
        start, size, heap, active = blocks[i]
        if start <= lo < start + size:
            names.append('%s heap block %#x size %#x %s +%#x' % (heap, start, size, 'used' if active else 'free',
                                                                 lo - start - 16))
    j = bisect.bisect_right(syms, (lo, '\xff')) - 1
    if j >= 0 and lo - syms[j][0] < 0x400 and not names:
        names.append('%s+%#x' % (syms[j][1], lo - syms[j][0]))
    return '; '.join(names) or '?'


def main(argv=None):
    args = sys.argv[1:] if argv is None else argv
    files = [x for i, x in enumerate(args) if not x.startswith('--') and (i == 0 or not args[i - 1].startswith('--'))]
    if len(files) < 2 or '--help' in args:
        sys.exit(__doc__)
    opt = lambda k, d=None: args[args.index(k) + 1] if k in args else d
    a, b = Rdram(files[0]), Rdram(files[1])
    top = int(opt('--top', '40'))
    gap = int(opt('--gap', '16'), 0)
    noise = load_noise(opt('--noise'))
    syms = load_syms(opt('--syms'))
    preset = preset_for(opt('--game-id'))
    heaps = dict(preset['heaps'])
    if opt('--heaps'):
        heaps = {kv.split('=')[0]: int(kv.split('=')[1], 16) for kv in opt('--heaps').split(',') if '=' in kv}
    fb = preset['framebufs']
    if opt('--framebufs'):
        p = opt('--framebufs').split(':')
        fb = (int(p[0], 16), int(p[1]) if len(p) > 1 else 3, int(p[2], 0) if len(p) > 2 else 320 * 240 * 2)
    fbs = [a.w(fb[0] + 4 * k) for k in range(fb[1])] if fb else []
    fb_size = fb[2] if fb else 0
    blocks = heap_blocks(a, heaps)
    rs = ranges(a, b, gap, noise)
    total = sum(hi - lo for lo, hi in rs)
    print('%d differing ranges, %d bytes in all; framebuffers at %s' % (
        len(rs), total, ' '.join('%#x' % f for f in fbs) or 'unknown'))
    named = [(hi - lo, lo, hi, describe(lo, hi, syms, noise, fbs, fb_size, blocks)) for lo, hi in rs]
    unexplained = [x for x in named if not x[3].startswith(('noise', 'framebuffer'))]
    print('%d ranges not noise or framebuffer' % len(unexplained))
    for size, lo, hi, what in sorted(named, key=lambda x: (x[3].startswith(('noise', 'framebuffer')), -x[0]))[:top]:
        words = []
        for addr in range(lo, min(hi, lo + 16), 4):
            words.append('%08x/%08x' % (a.w(addr), b.w(addr)))
        print('%#010x-%#010x %6d  %-60s %s' % (lo, hi, size, what[:60], ' '.join(words)))


if __name__ == '__main__':
    main()
