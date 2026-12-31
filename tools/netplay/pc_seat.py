"""One player's PC in a match between real computers, played by itself: it starts a released game in a portable copy of
its own, works online play's screen over the running game with keys as a player does (hosts with a room code, or joins
by one), so that the match starts the game over as a player's does, plays emulated pads, and leaves the copy's recording, timing log and pictures in a folder. two_pc.py runs one on each of two machines
and compares what they leave. np_test.py is the test for one machine; this one is for a real network between two.

  python -I pc_seat.py host|join --game <release folder> --exe <program> --rom <ROM> --game-id <id> --out <dir>
      [--seconds 300] [--pads random:1 | script:<file>] [--window 1280x720] [--config <folder>] [--name Player]
      [--env NAME=VALUE]... [--online-at 300]

The screen opens by itself, --online-at frames after the game's boot (MPNET_ONLINE_AT): the way to it through each
game's own menus is that game's to check.

The two talk through files in --out: a host writes the room's code to code.txt; a guest waits for join.txt, which
two_pc.py fills with it; a host presses Start when start.txt is there; both end at --seconds or when stop.txt is.
state.txt says where it is: window, room, match, done, or "failed: <why>". The room's code is read from the program's
own memory, the text the menu shows. The room code and the logs' addresses are for the two machines only: never post them.

On Windows it posts keys to the window of the program it started and draws only that window (PrintWindow). On Linux it
plays the Linux program, or, when --exe is a Windows one (.exe), that one under Wine, in an X display ($DISPLAY), with
xdotool and ImageMagick's import.
"""
import argparse
import ctypes
import json
import os
import re
import shutil
import signal
import struct
import subprocess
import sys
import time
import zlib

WINDOWS = os.name == 'nt'
CODE = re.compile(rb'Room Code: ([0-9A-Z]{4}-[0-9A-Z]{4}-[0-9A-Z]{4})')


def scan(read, regions):
    """The newest-looking code in memory: the menu's own label."""
    for start, size in regions:
        at = start
        tail = b''
        while at < start + size:
            data = read(at, min(16 << 20, start + size - at))
            if not data:
                break
            m = CODE.search(tail + data)
            if m:
                return m.group(1).decode()
            tail = data[-40:]
            at += len(data)
    return None


class WindowsGame:
    KEYS = {'down': (0x28, 0x150), 'up': (0x26, 0x148), 'left': (0x25, 0x14B), 'right': (0x27, 0x14D),
            'enter': (0x0D, 0x1C), 'tab': (0x09, 0x0F), 'backspace': (0x08, 0x0E)}

    def __init__(self, cmd, cwd, env, log):
        from ctypes import wintypes
        self.w = wintypes
        self.u, self.k, self.g = ctypes.WinDLL('user32'), ctypes.WinDLL('kernel32'), ctypes.WinDLL('gdi32')
        self.u.SetProcessDPIAware()
        for f, args in ((self.u.PostMessageW, [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]),
                        (self.u.GetDC, [wintypes.HWND]), (self.u.PrintWindow, [wintypes.HWND, wintypes.HDC, wintypes.UINT]),
                        (self.g.CreateCompatibleDC, [wintypes.HDC]), (self.g.SelectObject, [wintypes.HDC, wintypes.HANDLE]),
                        (self.g.CreateCompatibleBitmap, [wintypes.HDC, ctypes.c_int, ctypes.c_int]),
                        (self.g.DeleteObject, [wintypes.HANDLE]), (self.g.DeleteDC, [wintypes.HDC]),
                        (self.u.ReleaseDC, [wintypes.HWND, wintypes.HDC]),
                        (self.k.VirtualQueryEx, [wintypes.HANDLE, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t]),
                        (self.k.ReadProcessMemory, [wintypes.HANDLE, ctypes.c_void_p, ctypes.c_void_p,
                                                    ctypes.c_size_t, ctypes.c_void_p])):
            f.argtypes = args
        for f in (self.u.GetDC, self.g.CreateCompatibleDC, self.g.CreateCompatibleBitmap, self.g.SelectObject):
            f.restype = wintypes.HANDLE
        self.proc = subprocess.Popen(cmd, cwd=cwd, env=env, stdout=log, stderr=log)
        self.hwnd = None

    def alive(self):
        return self.proc.poll() is None

    def find_window(self):
        found = []

        @ctypes.WINFUNCTYPE(ctypes.c_bool, self.w.HWND, self.w.LPARAM)
        def each(h, _):
            pid, r = self.w.DWORD(), self.w.RECT()
            self.u.GetWindowThreadProcessId(h, ctypes.byref(pid))
            if pid.value == self.proc.pid and self.u.IsWindowVisible(h) and self.u.GetClientRect(h, ctypes.byref(r)):
                if r.right > 300:
                    found.append(h)
            return True
        self.u.EnumWindows(each, 0)
        self.hwnd = found[0] if found else None
        return self.hwnd is not None

    def key(self, name):
        vk, sc = self.KEYS[name]
        self.u.PostMessageW(self.hwnd, 0x100, vk, (sc << 16) | 1)
        time.sleep(0.12)
        self.u.PostMessageW(self.hwnd, 0x101, vk, ctypes.c_long(0xC0000001 | (sc << 16)).value)

    def type(self, text):
        for c in text.replace('-', ''):
            vk = ord(c.upper())
            sc = self.u.MapVirtualKeyW(vk, 0)
            self.u.PostMessageW(self.hwnd, 0x100, vk, (sc << 16) | 1)
            time.sleep(0.06)
            self.u.PostMessageW(self.hwnd, 0x101, vk, ctypes.c_long(0xC0000001 | (sc << 16)).value)
            time.sleep(0.06)

    def shot(self, path):
        pid, r = self.w.DWORD(), self.w.RECT()
        self.u.GetWindowThreadProcessId(self.hwnd, ctypes.byref(pid))
        if pid.value != self.proc.pid:  # never another program's window
            return
        self.u.GetClientRect(self.hwnd, ctypes.byref(r))
        w, h = r.right, r.bottom
        dc = self.u.GetDC(self.hwnd)
        mem, bmp = self.g.CreateCompatibleDC(dc), self.g.CreateCompatibleBitmap(dc, w, h)
        old = self.g.SelectObject(mem, bmp)
        self.u.PrintWindow(self.hwnd, mem, 3)
        head = (ctypes.c_uint32 * 10)(40, w, ctypes.c_uint32(-h).value, 1 | (32 << 16), 0, 0, 0, 0, 0, 0)
        buf = ctypes.create_string_buffer(w * h * 4)
        self.g.SelectObject(mem, old)
        self.g.GetDIBits(self.w.HDC(mem), self.w.HANDLE(bmp), 0, h, buf, head, 0)
        self.g.DeleteObject(bmp)
        self.g.DeleteDC(mem)
        self.u.ReleaseDC(self.hwnd, dc)
        # half size, as a PNG (python's own zlib, so it needs nothing installed)
        raw, rows = buf.raw, []
        for y in range(0, h - 1, 2):
            line = raw[y * w * 4:(y + 1) * w * 4]
            row = bytearray(3 * len(line[0::8]))
            row[0::3], row[1::3], row[2::3] = line[2::8], line[1::8], line[0::8]
            rows.append(b'\0' + bytes(row))

        def chunk(kind, data):
            return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
        with open(path, 'wb') as f:
            f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', (w + 1) // 2, len(rows), 8, 2, 0, 0, 0))
                    + chunk(b'IDAT', zlib.compress(b''.join(rows), 6)) + chunk(b'IEND', b''))

    def code(self):
        class Info(ctypes.Structure):
            _fields_ = [('base', ctypes.c_uint64), ('alloc', ctypes.c_uint64), ('aprot', ctypes.c_uint32),
                        ('part', ctypes.c_uint32), ('size', ctypes.c_uint64), ('state', ctypes.c_uint32),
                        ('prot', ctypes.c_uint32), ('type', ctypes.c_uint32), ('pad', ctypes.c_uint32)]
        h = int(self.proc._handle)
        regions, at, info = [], 0, Info()
        while self.k.VirtualQueryEx(h, at, ctypes.byref(info), ctypes.sizeof(info)):
            # committed, private, read-write, and not the game's memory (one region of hundreds of MB)
            if info.state == 0x1000 and info.type == 0x20000 and info.prot == 4 and info.size < (256 << 20):
                regions.append((info.base, info.size))
            at = info.base + info.size

        def read(a, n):
            b, got = ctypes.create_string_buffer(n), ctypes.c_size_t()
            self.k.ReadProcessMemory(h, a, b, n, ctypes.byref(got))
            return b.raw[:got.value]
        return scan(read, regions)

    def close(self):
        if self.hwnd:
            self.u.PostMessageW(self.hwnd, 0x10, 0, 0)
        try:
            self.proc.wait(20)
        except subprocess.TimeoutExpired:
            print('the game did not close in 20 s: stopped it', flush=True)
            self.proc.kill()


class WineGame:
    KEYS = {'down': 'Down', 'up': 'Up', 'left': 'Left', 'right': 'Right', 'enter': 'Return', 'tab': 'Tab',
            'backspace': 'BackSpace'}

    def __init__(self, cmd, cwd, env, log):
        prefix = os.path.join(os.path.expanduser('~'), 'wine')
        if not os.path.isdir(prefix):
            subprocess.run(['wine-prefix', prefix], check=True)
        env = dict(env, WINEPREFIX=prefix, WINEDEBUG='-all',
                   WINEDLLOVERRIDES='d3d12,d3d12core,dxgi,d3d11,d3d10core=n;mscoree,mshtml=;winealsa.drv,winepulse.drv=')
        self.env, self.name, self.hwnd, self.pid = env, os.path.basename(cmd[0]), None, None
        self.x('xdotool', 'mousemove', '7600', '2100')  # not over the menu: what the pointer is on takes the focus
        self.proc = subprocess.Popen(['wine-reap', 'wine'] + cmd, cwd=cwd, env=env, stdout=log, stderr=log,
                                     stdin=subprocess.DEVNULL)

    def alive(self):
        return self.proc.poll() is None

    def x(self, *a):
        return subprocess.run(a, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True).stdout

    def find_window(self):
        for line in self.x('xwininfo', '-root', '-tree').splitlines():
            m = re.match(r'\s+(0x[0-9a-f]+) "([^"]*Recompiled[^"]*)".*?(\d+)x(\d+)\+', line)
            if m and int(m.group(3)) > 300:
                self.hwnd = m.group(1)
        return self.hwnd is not None

    def key(self, name):
        self.x('xdotool', 'windowfocus', self.hwnd)
        self.x('xdotool', 'keydown', self.KEYS[name])
        time.sleep(0.12)
        self.x('xdotool', 'keyup', self.KEYS[name])

    def type(self, text):
        self.x('xdotool', 'windowfocus', self.hwnd)
        self.x('xdotool', 'type', '--delay', '90', text.replace('-', '').lower())

    def shot(self, path):
        self.x('import', '-window', self.hwnd, '-resize', '640x', path)

    def pids(self):
        for p in os.listdir('/proc'):
            if p.isdigit():
                try:
                    with open('/proc/%s/cmdline' % p, 'rb') as f:
                        first = f.read().split(b'\0')[0].decode('utf-8', 'replace')
                except OSError:
                    continue
                if first.replace('\\', '/').endswith(self.name):
                    yield int(p)

    def code(self):
        for pid in self.pids():
            regions = []
            with open('/proc/%d/maps' % pid) as f:
                for line in f:
                    span, prot = line.split()[:2]
                    a, b = (int(v, 16) for v in span.split('-'))
                    if prot.startswith('rw') and b - a < (256 << 20) and '/dev/' not in line:
                        regions.append((a, b - a))
            mem = open('/proc/%d/mem' % pid, 'rb', 0)

            def read(a, n):
                try:
                    mem.seek(a)
                    return mem.read(n)
                except (OSError, ValueError, OverflowError):
                    return b''
            c = scan(read, regions)
            if c:
                return c
        return None

    def close(self):
        for pid in self.pids():
            os.kill(pid, signal.SIGTERM)
        try:
            self.proc.wait(20)
        except subprocess.TimeoutExpired:
            self.proc.kill()
        subprocess.run(['wineserver', '-k'], env=self.env, stdin=subprocess.DEVNULL)


class LinuxGame(WineGame):
    """The Linux program itself, in the same X display. With no sound card, SDL's silent device, which keeps time too."""
    def __init__(self, cmd, cwd, env, log):
        if not os.path.isdir('/dev/snd'):
            env = dict(env, SDL_AUDIODRIVER='dummy')
        self.env, self.hwnd = env, None
        self.x('xdotool', 'mousemove', '7600', '2100')
        self.proc = subprocess.Popen(cmd, cwd=cwd, env=env, stdout=log, stderr=log, stdin=subprocess.DEVNULL)

    def pids(self):
        return [self.proc.pid] if self.alive() else []

    def close(self):
        self.proc.terminate()
        try:
            self.proc.wait(20)
        except subprocess.TimeoutExpired:
            print('the game did not close in 20 s: stopped it', flush=True)
            self.proc.kill()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('role', choices=('host', 'join'))
    for a in ('--game', '--exe', '--rom', '--game-id', '--out'):
        ap.add_argument(a, required=True)
    ap.add_argument('--seconds', type=float, default=300)
    ap.add_argument('--pads', default='')
    ap.add_argument('--window', default='1280x720')
    ap.add_argument('--config', default='', help='a folder of settings (general.json, graphics.json, sound.json, ...)')
    ap.add_argument('--save', default='', help='the player\'s save (the host\'s is the one played on); none: a new player')
    ap.add_argument('--more-rom', action='append', default=[], help='<file>=<name in the game\'s folder>')
    ap.add_argument('--name', default='')
    ap.add_argument('--online-at', type=int, default=300, help='frames after the boot that the screen opens at')
    ap.add_argument('--env', action='append', default=[])
    ap.add_argument('--shot-every', type=float, default=15)
    o = ap.parse_args()
    out = os.path.abspath(o.out)
    os.makedirs(os.path.join(out, 'shots'), exist_ok=True)
    f = lambda name: os.path.join(out, name)

    def state(s):
        with open(f('state.txt'), 'w') as fh:
            fh.write(s)
        print('%.1f %s' % (time.time(), s), flush=True)

    copy = f('copy')
    shutil.copytree(o.game, copy)
    open(os.path.join(copy, 'portable.txt'), 'w').close()
    shutil.copy(o.rom, os.path.join(copy, o.game_id + '.z64'))
    for m in o.more_rom:
        shutil.copy(m.rsplit('=', 1)[0], os.path.join(copy, m.rsplit('=', 1)[1]))
    if o.save:
        os.makedirs(os.path.join(copy, 'saves'), exist_ok=True)
        shutil.copy(o.save, os.path.join(copy, 'saves', o.game_id + '.bin'))
    if o.config:
        for name in os.listdir(o.config):
            shutil.copy(os.path.join(o.config, name), os.path.join(copy, name))
    with open(os.path.join(copy, 'online.txt'), 'w') as fh:
        fh.write('name=%s\nport=7100\naddress=\n' % (o.name or o.role))
    # the last frames' memory kept: a first difference then leaves both copies' memory at the very frame
    env = dict(os.environ, MPNET_LOG=out, MPNET_RECORD=f('match.rec'), MPNET_LAG=f('lag.txt'), MPNET_SNAPS='32',
               MPNET_ONLINE_AT=str(o.online_at), MPNET_CLIPBOARD='0')
    if o.pads.startswith('script:'):
        shutil.copy(o.pads[7:], os.path.join(copy, 'pads.txt'))
        o.pads = 'script:pads.txt'  # beside the program: the same name on Windows and under Wine
    if o.pads:
        env['MPNET_PADS'] = o.pads
    env.update(e.split('=', 1) for e in o.env)
    game = (WindowsGame if WINDOWS else WineGame if o.exe.endswith('.exe') else LinuxGame)([os.path.join(copy, o.exe), '--boot', '--window', o.window], copy, env, open(f('game.log'), 'w'))
    shots = [0]

    def shot(name):
        shots[0] += 1
        try:
            game.shot(os.path.join(out, 'shots', '%03d-%s.png' % (shots[0], name)))
        except Exception as e:  # a picture less is no reason to end a match
            print('no picture: %s' % e, flush=True)

    def wait(what, ready, seconds, every=0.5):
        end = time.time() + seconds
        while time.time() < end:
            if not game.alive():
                raise RuntimeError('the game ended while waiting for ' + what)
            if os.path.exists(f('stop.txt')):
                raise RuntimeError('stopped while waiting for ' + what)
            r = ready()
            if r:
                return r
            time.sleep(every)
        raise RuntimeError('no %s in %d s' % (what, seconds))

    def keys(names, gap=0.8):
        for n in names.split(','):
            game.key(n)
            time.sleep(gap)

    def content(name):
        try:
            with open(f(name), errors='replace') as fh:
                return fh.read().strip()
        except OSError:
            return ''

    rc = 1
    try:
        wait('window', game.find_window, 90)
        opened = "[netplay] test: online play's screen "
        wait('online screen', lambda: opened in content('game.log'), 120)
        if opened + 'opens' not in content('game.log'):
            raise RuntimeError("online play's screen can't open")
        time.sleep(2)
        shot('online')
        state('window')
        if o.role == 'host':
            keys('enter')  # Host a Room
            code = wait('room code', game.code, 40, 2)
            with open(f('code.txt'), 'w') as fh:
                fh.write(code)
            state('room')
            shot('room')
            wait('start.txt', lambda: os.path.exists(f('start.txt')), 1800)
            shot('ready')
            keys('left,enter')  # Start, at the left of Settings
        else:
            code = wait('join.txt', lambda: content('join.txt'), 1800)
            keys('right,enter')  # Room Code, in the box to join, right of Host with Room Code
            game.type(code)
            time.sleep(0.5)
            shot('code')
            keys('enter')
            time.sleep(10)
            shot('joined')
            keys('enter')  # Ready
            time.sleep(1)
            shot('ready')
            state('room')
        wait('match', lambda: os.path.exists(f('match.rec')) and os.path.getsize(f('match.rec')) > 100, 120)
        state('match')
        end, next_shot = time.time() + o.seconds, 0
        while time.time() < end and not os.path.exists(f('stop.txt')):
            if not game.alive():
                raise RuntimeError('the game ended in the match')
            if time.time() >= next_shot:
                shot('match')
                next_shot = time.time() + o.shot_every
            time.sleep(0.5)
        shot('end')
        rc = 0
    except RuntimeError as e:
        shot('failed')
        state('failed: %s' % e)
    finally:
        game.close()
        shutil.rmtree(copy, ignore_errors=True)
        if rc == 0:
            state('done')
    return rc


if __name__ == '__main__':
    sys.exit(main())
