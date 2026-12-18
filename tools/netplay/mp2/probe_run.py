"""Two copies of Mario Party 1 or 2 in lockstep, to see if they stay identical: ../np_test.py with that game's names.

python -I probe_run.py GAME SECONDS --game-dir DIR [--noise FILE] [--save FILE] [--out NAME] [--root DIR]
                       [any other np_test.py option]
  GAME 1 or 2. DIR: the installed game's folder (read only). Makes/refreshes portable test copies ROOT\\copies\\mpG\\A
  and B from it and from %LOCALAPPDATA%\\MarioParty[2]Recompiled (read only): program files, settings, the stored
  ROM copy, saves, mods. ROOT defaults to mp-netplay-probe in the system's temp folder. Sound off, unfocused.
  --save FILE: the two copies start from this save (a saved party; put back after the run).
  A screenshot of each copy every 30 s (np_test.py's --every 30000), the first difference taken apart by
  ../rdiff.py with MP2's heaps.
  Results: ROOT\\runs\\<out>\\seat0|seat1 (netplay-seatN.txt; report.txt says the first difference).
The copies hold the ROM: they stay outside git, never uploaded.

From drwienerful's mario-party-netplay-handover (tools/mp2/probe_run.py), Copyright (C) 2026 drwienerful,
GPL-3.0-or-later. Adapted: it runs ../np_test.py (network play on 127.0.0.1, the engine core's MPNET_*) instead of
the shared-memory pair, and the game's folder is an argument. Gone: --fake-pad (the core has no fake pad; MP2's
copies played themselves through a test script built into his MP2 mod, which isn't here) and the placing of the
windows on a second monitor (they start unfocused instead). Copying his mod and DLL into the copies is gone too: the
netplay core is in the engine.
"""
import os
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
GAMES = {
    '1': dict(exe='MarioPartyRecompiled.exe', appdata='MarioPartyRecompiled', rom='marioparty.n64.us.1.0.z64'),
    '2': dict(exe='MarioParty2Recompiled.exe', appdata='MarioParty2Recompiled', rom='marioparty2.n64.us.1.0.z64'),
}
OWN = ('--game-dir', '--save', '--out', '--root', '--fake-pad')


def main():
    a = sys.argv[1:]
    if len(a) < 2 or a[0] not in GAMES or '--game-dir' not in a or '--help' in a:
        sys.exit(__doc__)
    g, secs = a[0], a[1]
    opt = lambda k, d=None: a[a.index(k) + 1] if k in a else d
    info = GAMES[g]
    root = opt('--root') or os.path.join(tempfile.gettempdir(), 'mp-netplay-probe')
    out = os.path.join(root, 'runs', opt('--out', 'mp%s-%d' % (g, int(time.time()))))
    if '--fake-pad' in a:
        print('note: --fake-pad is gone (the engine core has no fake pad); the copies play as their game does')
    rest = []
    i = 2
    while i < len(a):
        if a[i] in OWN:
            i += 2
            continue
        rest.append(a[i])
        i += 1
    cmd = [sys.executable, '-I', os.path.join(os.path.dirname(HERE), 'np_test.py'), secs,
           '--exe', os.path.join(opt('--game-dir'), info['exe']),
           '--config-dir', os.path.join(os.environ.get('LOCALAPPDATA', root), info['appdata']),
           '--game-id', info['rom'][:-4], '--copies', os.path.join(root, 'copies', 'mp' + g), '--out', out]
    if '--every' not in rest:
        cmd += ['--every', '30000']
    if opt('--save'):
        cmd += ['--seat-save', '0:' + os.path.abspath(opt('--save')), '--seat-save', '1:' + os.path.abspath(opt('--save'))]
    r = subprocess.run(cmd + rest)
    print('results:', out)
    for s in range(2):
        d = os.path.join(out, 'seat%d' % s)
        if os.path.isdir(d):
            print('== seat%d: %s' % (s, ', '.join(sorted(os.listdir(d)))))
    sys.exit(r.returncode)


if __name__ == '__main__':
    main()
