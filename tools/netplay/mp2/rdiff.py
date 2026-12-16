"""Compare two RDRAM files of Mario Party 2 (or 1) and say what each differing spot is: ../rdiff.py with MP2's heaps.

python -I rdiff.py A.bin B.bin [--noise FILE] [--syms FILE] [--top N] [--gap BYTES] [...]

RDIFF_GAME=1 for Mario Party 1 (no heaps known), else Mario Party 2 (perm and temp heaps at 0x800DEFD0 /
0x800DEFE0). Give --syms the game's datasyms.toml (marioparty2.us.datasyms.toml, say) to name data symbols. Every
other option is ../rdiff.py's.

From drwienerful's mario-party-netplay-handover (tools/mp2/rdiff.py), Copyright (C) 2026 drwienerful,
GPL-3.0-or-later. Adapted: his was a copy of tools/rdiff.py with MP2's addresses; here it calls ../rdiff.py, which
knows them (--game-id mp2), and the symbol file is an argument instead of a path in his repo.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import rdiff  # noqa: E402


def main():
    args = sys.argv[1:]
    if len(args) < 2 or '--help' in args:
        sys.exit(__doc__)
    if '--game-id' not in args:
        args += ['--game-id', 'mp1' if os.environ.get('RDIFF_GAME', '2') == '1' else 'mp2']
    rdiff.main(args)


if __name__ == '__main__':
    main()
