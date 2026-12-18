"""Read, print and compare netplay recordings (the files MPNET_RECORD writes, and MPNET_REPLAY plays back).

python -I np_record.py show FILE [--from F] [--count N]
python -I np_record.py compare A.rec B.rec [C.rec ...]

A recording is little-endian: a head (u32 0x524E504D "MPNR", u32 version 3, u32 seat, u32 seats, u32 input delay,
f32 the play aspect (the window shape the match played by; version 1 has none), u8 length + the game id), then one
record a frame: u32 frame, 13 u32 (the facts, pads[4 ports][2 reads], err[4 ports]), u32 the facts' age (how many
frames before this one they were taken; versions 1 and 2 have none), u64 the fingerprint's sum. A u32 0xFFFFFFFF marks
a restart: the next frames are the new match's, from 0.
A pad reading is button << 16 | stick x << 8 | stick y (shown as buttons(x,y)); err 8 is "no controller in that
port" (shown as --).

show: the head and the frames, one line each. compare: whether every recording holds the same frames (inputs and
sums) as the first, match by match; the seat is left out, as it differs by design. Exit code 0 when the same.

From drwienerful's mario-party-netplay-handover (tools/np_record.py), Copyright (C) 2026 drwienerful,
GPL-3.0-or-later. Adapted: his np_record.py recorded the game windows to a video (that is np_video.py here); this
one reads the engine core's recording format, and np_test.py uses it to check that every seat recorded the same.
"""
import struct
import sys

MAGIC = 0x524E504D
RESTART = 0xFFFFFFFF
FRAME = struct.Struct('<I14IQ')  # frame, facts, pads[4][2], err[4], age, sum
FRAME_2 = struct.Struct('<I13IQ')  # versions 1 and 2: no age
PORTS, READS = 4, 2
NO_CONTROLLER = 8


def load(path):
    """The head and the matches: a list (one per match, restarts split them) of (frame, inputs, sum): inputs the
    13 words, then the facts' age from version 3."""
    data = open(path, 'rb').read()
    if len(data) < 21:
        raise ValueError('%s: too short for a recording' % path)
    magic, version, seat, seats, delay = struct.unpack_from('<5I', data, 0)
    if magic != MAGIC or version not in (1, 2, 3):
        raise ValueError('%s: not a netplay recording (version 1 to 3)' % path)
    frame = FRAME if version >= 3 else FRAME_2
    words = 14 if version >= 3 else 13
    at = 20
    aspect = 0.0
    if version >= 2:  # the play aspect, a float
        aspect = struct.unpack_from('<f', data, at)[0]
        at += 4
    n = data[at]
    game = data[at + 1:at + 1 + n].decode('utf-8', 'replace')
    rec = {'seat': seat, 'seats': seats, 'delay': delay, 'aspect': aspect, 'game': game, 'matches': [[]],
           'cut': False}
    at += 1 + n
    while at + 4 <= len(data):
        f = struct.unpack_from('<I', data, at)[0]
        if f == RESTART:
            rec['matches'].append([])
            at += 4
            continue
        if at + frame.size > len(data):
            rec['cut'] = True  # the game closed in the middle of a write
            break
        v = frame.unpack_from(data, at)
        rec['matches'][-1].append((v[0], v[1:1 + words], v[1 + words]))
        at += frame.size
    return rec


def frames(rec):
    return sum(len(m) for m in rec['matches'])


def pad_text(inputs, port):
    err = inputs[1 + PORTS * READS + port]
    if err == NO_CONTROLLER:
        return '--'
    reads = []
    for r in range(READS):
        p = inputs[1 + port * READS + r]
        x, y = (p >> 8) & 0xFF, p & 0xFF
        reads.append('%04x(%+d,%+d)' % (p >> 16, x - 256 if x > 127 else x, y - 256 if y > 127 else y))
    text = reads[0] if reads[1] == reads[0] else '/'.join(reads)
    return text + (' err%x' % err if err else '')


def show(path, start, count):
    rec = load(path)
    print('%s: game %s, seat %d of %d, input delay %d, play aspect %.4f, %d frames in %d match(es)%s' % (
        path, rec['game'], rec['seat'], rec['seats'], rec['delay'], rec['aspect'], frames(rec), len(rec['matches']),
        ', cut short at the end' if rec['cut'] else ''))
    shown = 0
    for k, match in enumerate(rec['matches']):
        if k and shown < count:
            print('-- restart: match %d --' % (k + 1))
        for f, inputs, s in match:
            if f < start or shown >= count:
                continue
            shown += 1
            print('%6d facts %08x  %s  sum %016x' % (f, inputs[0], '  '.join(
                'p%d %-16s' % (p, pad_text(inputs, p)) for p in range(PORTS)), s))


def compare(recs):
    """(same, lines): whether each recording holds the first's frames, match by match, on the frames they share."""
    a = recs[0]
    lines, same = [], True
    for b in recs[1:]:
        what = []
        for key in ('game', 'seats', 'delay', 'aspect'):
            if a[key] != b[key]:
                what.append('%s %s / %s' % (key, a[key], b[key]))
        if len(a['matches']) != len(b['matches']):
            what.append('%d / %d matches (restarts)' % (len(a['matches']), len(b['matches'])))
        shared = 0
        for k, (ma, mb) in enumerate(zip(a['matches'], b['matches'])):
            n = min(len(ma), len(mb))
            shared += n
            fi = next((i for i in range(n) if ma[i][1] != mb[i][1] or ma[i][0] != mb[i][0]), None)
            fs = next((i for i in range(n) if ma[i][2] != mb[i][2]), None)
            if fi is not None:
                what.append('match %d: inputs differ first at frame %d' % (k + 1, ma[fi][0]))
            if fs is not None:
                what.append('match %d: fingerprint differs first at frame %d' % (k + 1, ma[fs][0]))
        same = same and not what
        lines.append('seat %d vs seat %d: %d shared frames, %s' % (a['seat'], b['seat'], shared,
                                                                  '; '.join(what) if what else 'identical'))
    return same, lines


def main():
    args = sys.argv[1:]
    if len(args) < 2 or args[0] not in ('show', 'compare') or '--help' in args:
        sys.exit(__doc__)
    if args[0] == 'show':
        start = int(args[args.index('--from') + 1]) if '--from' in args else 0
        count = int(args[args.index('--count') + 1]) if '--count' in args else 1 << 30
        show(args[1], start, count)
        return
    files = [a for a in args[1:] if not a.startswith('--')]
    if len(files) < 2:
        sys.exit('compare takes two recordings or more')
    recs = [load(f) for f in files]
    for f, r in zip(files, recs):
        print('%s: seat %d, %d frames, %d match(es)' % (f, r['seat'], frames(r), len(r['matches'])))
    same, lines = compare(recs)
    for line in lines:
        print(line)
    print('SAME' if same else 'DIFFERENT')
    sys.exit(0 if same else 1)


if __name__ == '__main__':
    main()
