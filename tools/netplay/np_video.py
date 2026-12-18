"""Record the running test copies' game windows side by side into an .mp4 (for showing online play).

python -I np_video.py OUT.mp4 [SECONDS=60] --exes PATH[,PATH...] [--fps 30] [--wait 120]

Pictures come only from the games' own windows (PrintWindow: each window draws itself), never from the screen, so
nothing else on the monitor can end up in the video. Finds the game processes running from the given program
files (np_test.py's copies: <copies>\\A\\<exe>, <copies>\\B\\<exe>), waits until each has a window, then records.
Encoding: ffmpeg (FFMPEG env var, else ShareX's or Krita's copy, else PATH), H.264. No sound (the games' sound
isn't captured). Windows only.

np_test.py takes its screenshots with shot() below, the same capture.

From drwienerful's mario-party-netplay-handover (tools/np_record.py), Copyright (C) 2026 drwienerful,
GPL-3.0-or-later. Adapted: renamed (np_record.py reads recordings now); the copies' program files are an argument
(--exes) instead of his test-copy folders and MP3's program name.
"""
import ctypes
import os
import shutil
import struct
import subprocess
import sys
import time
import zlib
from ctypes import wintypes as wt

u32 = ctypes.windll.user32 if os.name == 'nt' else None
g32 = ctypes.windll.gdi32 if os.name == 'nt' else None
if u32:
    u32.SetProcessDPIAware()  # window sizes in real pixels
GAP = 8
BLACK = bytes((0, 0, 0, 255))
GREY = bytes((24, 24, 24, 255))


def ffmpeg_exe():
    for p in (os.environ.get('FFMPEG'), shutil.which('ffmpeg')):
        if p and os.path.exists(p):
            return p
    raise SystemExit('ffmpeg not found: set FFMPEG to ffmpeg.exe')


def pids_by_exe(exes):
    """For each program file, the ids of the processes running it."""
    names = sorted({os.path.basename(e) for e in exes})
    filt = ' or '.join("Name='%s'" % n.replace("'", "''") for n in names)
    out = subprocess.run(['powershell', '-NoProfile', '-Command',
                          "Get-CimInstance Win32_Process -Filter \"%s\" | "
                          "ForEach-Object { \"$($_.ProcessId)|$($_.ExecutablePath)\" }" % filt],
                         capture_output=True, text=True).stdout
    res = []
    for e in exes:
        exe = os.path.abspath(e).lower()
        res.append([int(l.split('|')[0]) for l in out.splitlines() if '|' in l and l.split('|', 1)[1].lower() == exe])
    return res


def windows_of(pids):
    """The visible windows these processes own, biggest first."""
    pids = set(pids)
    found = []

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def cb(h, _):
        pid = wt.DWORD()
        u32.GetWindowThreadProcessId(h, ctypes.byref(pid))
        if pid.value in pids and u32.IsWindowVisible(h):
            w, hh = client_size(h)
            found.append((w * hh, h))
        return True
    u32.EnumWindows(cb, 0)
    return [h for _, h in sorted(found, key=lambda x: -x[0])]


def game_window(pids):
    w = windows_of(pids)
    return w[0] if w else None


class BIH(ctypes.Structure):
    _fields_ = [('biSize', wt.DWORD), ('biWidth', wt.LONG), ('biHeight', wt.LONG), ('biPlanes', wt.WORD),
                ('biBitCount', wt.WORD), ('biCompression', wt.DWORD), ('biSizeImage', wt.DWORD),
                ('biXPelsPerMeter', wt.LONG), ('biYPelsPerMeter', wt.LONG), ('biClrUsed', wt.DWORD),
                ('biClrImportant', wt.DWORD)]


def client_size(hwnd):
    r = (wt.LONG * 4)()  # a RECT: left, top, right, lower edge; a client rect starts at 0, 0
    u32.GetClientRect(hwnd, r)
    return r[2], r[3]


def grab_rows(hwnd, w, hh):
    """The window's client area as hh rows of w BGRA pixels: PrintWindow (PW_CLIENTONLY | PW_RENDERFULLCONTENT)
    into a fresh client DC and bitmap each time."""
    cw, ch = client_size(hwnd)
    blank = BLACK * w
    if cw <= 0 or ch <= 0:
        return [blank] * hh
    wdc = u32.GetDC(hwnd)
    mdc = g32.CreateCompatibleDC(wdc)
    bmp = g32.CreateCompatibleBitmap(wdc, cw, ch)
    g32.SelectObject(mdc, bmp)
    u32.PrintWindow(hwnd, mdc, 3)
    bi = BIH(ctypes.sizeof(BIH), cw, -ch, 1, 32, 0, 0, 0, 0, 0, 0)
    buf = ctypes.create_string_buffer(cw * ch * 4)
    g32.GetDIBits(mdc, bmp, 0, ch, buf, ctypes.byref(bi), 0)
    g32.DeleteObject(bmp)
    g32.DeleteDC(mdc)
    u32.ReleaseDC(hwnd, wdc)
    raw = buf.raw
    rows = []
    for y in range(hh):
        if y < ch:
            row = raw[y * cw * 4:y * cw * 4 + min(cw, w) * 4]
            rows.append(row + blank[len(row):])
        else:
            rows.append(blank)
    return rows


def shot(hwnd, path):
    """A PNG of one window's client area (PrintWindow). False when the window has no size."""
    w, hh = client_size(hwnd)
    if w <= 0 or hh <= 0:
        return False
    rows = bytearray()
    for line in grab_rows(hwnd, w, hh):
        rows.append(0)
        px = bytearray(w * 3)
        px[0::3], px[1::3], px[2::3] = line[2::4], line[1::4], line[0::4]
        rows += px
    chunk = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, hh, 8, 2, 0, 0, 0)) +
                           chunk(b'IDAT', zlib.compress(bytes(rows), 6)) + chunk(b'IEND', b''))
    return True


def main():
    args = sys.argv[1:]
    opt = lambda k, d: args[args.index(k) + 1] if k in args else d
    pos = [a for i, a in enumerate(args) if not a.startswith('--') and (i == 0 or not args[i - 1].startswith('--'))]
    if not pos or '--exes' not in args or '--help' in args:
        sys.exit(__doc__)
    out = pos[0]
    secs = float(pos[1]) if len(pos) > 1 else 60
    fps = int(opt('--fps', '30'))
    exes = opt('--exes', '').split(',')
    t0 = time.time()
    wins = []
    while time.time() - t0 < float(opt('--wait', '120')):
        wins = [game_window(p) for p in pids_by_exe(exes)]
        if wins and all(wins):
            break
        time.sleep(1)
    if not wins or not all(wins):
        raise SystemExit('the game windows did not appear')
    time.sleep(1)
    w, hh = 0, 0
    for h in wins:
        cw, ch = client_size(h)
        w, hh = max(w, cw), max(hh, ch)
    w -= w % 2
    hh -= hh % 2
    total_w = w * len(wins) + GAP * (len(wins) - 1)
    gap = GREY * GAP
    ff = subprocess.Popen([ffmpeg_exe(), '-hide_banner', '-loglevel', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'bgra',
                           '-s', '%dx%d' % (total_w, hh), '-r', str(fps), '-i', '-', '-c:v', 'libx264', '-preset', 'veryfast',
                           '-crf', '18', '-pix_fmt', 'yuv420p', '-movflags', '+faststart', out], stdin=subprocess.PIPE)
    n, start = 0, time.time()
    print('recording %d window(s), %dx%d, %d s' % (len(wins), total_w, hh, secs), flush=True)
    while time.time() - start < secs:
        due = int((time.time() - start) * fps) + 1  # frames that should exist by now (real time kept)
        if not all(u32.IsWindow(h) for h in wins):
            break
        parts = [grab_rows(h, w, hh) for h in wins]
        frame = b''.join(gap.join(p[y] for p in parts) for y in range(hh))
        while n < due:
            ff.stdin.write(frame)
            n += 1
    ff.stdin.close()
    ff.wait()
    print('saved %s: %d frames (%.1f s)' % (out, n, n / fps))


if __name__ == '__main__':
    main()
