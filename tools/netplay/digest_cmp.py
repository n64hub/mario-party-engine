"""Compare two runs frame by frame, by the fingerprints in their recordings (MPNET_RECORD files).

python -I digest_cmp.py A.rec B.rec [--detail N]

Prints the first frame where the game memory's fingerprint differs, and on how many of the shared frames it differs.
Then what else differs on those frames: the facts, and which controller ports. --detail N lists the first N
differing frames (default 3). Use it on two seats of one np_test.py run, or on a recording and a replay's
recording of it.

From drwienerful's mario-party-netplay-handover (tools/digest_cmp.py), Copyright (C) 2026 drwienerful,
GPL-3.0-or-later. Adapted: the engine core writes no digest files (MP3NDG1/2) any more. A recording keeps one sum
of the fingerprint a frame, so the random seed, refresh counter, overlay, the named blocks (GwPlayer...) and the
256 buckets are gone from here, and so is --ignore. To see where memory differs, run rdiff.py on the RDRAM files
saved at the first difference, or read the host's "areas of 32 KB differ" lines in its netplay-seat0.txt.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import np_record  # noqa: E402

PORTS, READS = np_record.PORTS, np_record.READS


def flat(rec):
    """Every frame of every match, in order, as (match, frame, inputs, sum)."""
    return [(k, f, i, s) for k, m in enumerate(rec['matches']) for f, i, s in m]


def what_differs(a, b):
    d = []
    if a[2][0] != b[2][0]:
        d.append('facts %08x/%08x' % (a[2][0], b[2][0]))
    for p in range(PORTS):
        lo, hi = 1 + p * READS, 1 + (p + 1) * READS
        if a[2][lo:hi] != b[2][lo:hi] or a[2][1 + PORTS * READS + p] != b[2][1 + PORTS * READS + p]:
            d.append('port %d' % p)
    return d


def main():
    args = sys.argv[1:]
    files = [x for i, x in enumerate(args) if not x.startswith('--') and (i == 0 or args[i - 1] != '--detail')]
    if len(files) < 2 or '--help' in args:
        sys.exit(__doc__)
    detail = int(args[args.index('--detail') + 1]) if '--detail' in args else 3
    ra, rb = np_record.load(files[0]), np_record.load(files[1])
    A, B = flat(ra), flat(rb)
    # Frames line up by (match, frame): a restart starts the frame numbers again.
    bi = {(k, f): (k, f, i, s) for k, f, i, s in B}
    pairs = [(x, bi[(x[0], x[1])]) for x in A if (x[0], x[1]) in bi]
    print('frames: %d / %d, comparing %d' % (len(A), len(B), len(pairs)))
    first, count, shown = None, 0, 0
    for a, b in pairs:
        if a[3] != b[3]:
            count += 1
            if first is None:
                first = a
            if shown < detail:
                shown += 1
                d = what_differs(a, b)
                print('match %d frame %d: fingerprint %016x/%016x; inputs %s' % (
                    a[0] + 1, a[1], a[3], b[3], ', '.join(d) if d else 'same'))
    if first is None:
        print('IDENTICAL fingerprints on all %d shared frames' % len(pairs))
    else:
        print('first difference: match %d frame %d; the fingerprint differs on %d of %d shared frames' % (
            first[0] + 1, first[1], count, len(pairs)))
    k = next((a for a, b in pairs if a[2][0] != b[2][0]), None)
    print('first facts difference: %s' % ('none' if k is None else 'match %d frame %d' % (k[0] + 1, k[1])))
    for p in range(PORTS):
        k = next((a for a, b in pairs if 'port %d' % p in what_differs(a, b)), None)
        print('first port %d difference: %s' % (p, 'none' if k is None else 'match %d frame %d' % (k[0] + 1, k[1])))


if __name__ == '__main__':
    main()
