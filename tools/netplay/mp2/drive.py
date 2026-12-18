"""One MP2 test copy to play by hand (tests: e.g. playing into a party to make a save the tests start from).

python -I drive.py start --game-dir DIR [--fresh-save] [--root ROOT]
                          make/refresh ROOT\\copies\\mp2-drive from the installed game in DIR (keeps its own save
                          unless --fresh-save, which makes it again with %LOCALAPPDATA%'s, read only) and start it:
                          muted, unfocused. It reads controllers only while its window has focus: click it and play.
python -I drive.py shot [--root ROOT]   a screenshot of its window to ROOT\\runs\\drive\\now.png (and a numbered copy)
python -I drive.py stop [--root ROOT]   close the copy (only that one, by its process id)
ROOT defaults to mp-netplay-probe in the system's temp folder. The copy's saves are in ROOT\\copies\\mp2-drive\\saves.
The copy holds the ROM: it stays outside git.

From drwienerful's mario-party-netplay-handover (tools/mp2/drive.py), Copyright (C) 2026 drwienerful,
GPL-3.0-or-later. Adapted: "press" is gone. It steered controller 1 from a file through his DLL's fake pad
(MP3NET_FAKE_PAD=4, MP3NET_DRIVE), and the engine core has no fake pad: play the copy by hand instead. The game's
folder is an argument, and the copy is made by ../np_test.py's make_copy (without his mod and DLL: the core is in the
engine). The window is no longer moved to a second monitor.
"""
import json
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
import np_test  # noqa: E402
import probe_run as pr  # noqa: E402

args = sys.argv[1:]
ROOT = args[args.index('--root') + 1] if '--root' in args else os.path.join(tempfile.gettempdir(), 'mp-netplay-probe')
DEST = os.path.join(ROOT, 'copies', 'mp2-drive')
RUN = os.path.join(ROOT, 'runs', 'drive')
STATE = os.path.join(RUN, 'state.json')
GAME = pr.GAMES['2']


def state():
    return json.load(open(STATE)) if os.path.exists(STATE) else {}


def window():
    import np_video
    pid = state().get('pid')
    return (np_video.windows_of([pid]) or [None])[0] if pid else None


def take_shot():
    import np_video
    h = window()
    if not h:
        print('no window (not running?)')
        return
    st = state()
    n = st.get('shots', 0) + 1
    st['shots'] = n
    json.dump(st, open(STATE, 'w'))
    np_video.shot(h, os.path.join(RUN, 'now.png'))
    np_video.shot(h, os.path.join(RUN, 'shot-%03d.png' % n))
    print('shot', n, os.path.join(RUN, 'now.png'))


def start(game_dir, fresh):
    os.makedirs(RUN, exist_ok=True)
    keep = None
    sv = os.path.join(DEST, 'saves')
    if not fresh and os.path.isdir(sv):
        keep = {f: open(os.path.join(sv, f), 'rb').read() for f in os.listdir(sv) if os.path.isfile(os.path.join(sv, f))}
    exe = os.path.join(game_dir, GAME['exe'])
    np_test.make_copy(exe, os.path.join(os.environ.get('LOCALAPPDATA', ROOT), GAME['appdata']), DEST,
                      fresh=fresh)
    if keep:
        for f, b in keep.items():
            open(os.path.join(sv, f), 'wb').write(b)
    env = {k: v for k, v in os.environ.items() if not k.startswith('MPNET_')}
    env['SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS'] = '0'
    si = subprocess.STARTUPINFO()
    si.dwFlags |= 1
    si.wShowWindow = 4  # SW_SHOWNOACTIVATE
    # Detached, in its own process group: it outlives this command.
    proc = subprocess.Popen([os.path.join(DEST, GAME['exe'])], cwd=DEST, env=env, startupinfo=si,
                            stdout=open(os.path.join(RUN, 'game-out.txt'), 'w'), stderr=subprocess.STDOUT,
                            creationflags=0x00000008 | 0x00000200)
    json.dump({'pid': proc.pid, 'shots': 0}, open(STATE, 'w'))
    print('started, pid', proc.pid)


def stop():
    import np_video
    pid = state().get('pid')
    if pid and pid not in np_video.pids_by_exe([os.path.join(DEST, GAME['exe'])])[0]:
        print('process %d is not the copy any more (it closed): nothing to stop' % pid)
    elif pid:
        subprocess.run(['taskkill', '/PID', str(pid), '/F'], capture_output=True)
        print('stopped', pid)


if __name__ == '__main__':
    c = args[0] if args else ''
    if c == 'start' and '--game-dir' in args:
        start(args[args.index('--game-dir') + 1], '--fresh-save' in args)
    elif c == 'shot':
        take_shot()
    elif c == 'stop':
        stop()
    elif c == 'press':
        sys.exit('press is gone: the engine core has no fake pad. Click the copy\'s window and play it by hand.')
    else:
        sys.exit(__doc__)
