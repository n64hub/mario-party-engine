"""Start Mario Party 3 and watch which game screen (overlay) is running; record the game state when a party starts.

python -I memwatch.py --exe GAME.exe [OUT_DIR] [--ovl-table FILE]
    (OUT_DIR default: mpnet-partystart-<time> in the system's temp folder)

Use a test copy's program (np_test.py's copies), not the real install. Play as usual. Every screen change is
printed (overlay number, and its name when --ovl-table gives the decomp's include/ovl_table.h). The first time the
party launcher (overlay 0x47) starts, it saves into OUT_DIR:
  - gw_before.json / gw_after.json: GwCommon, GwSystem, GwStory, GwPlayer as hex, from the last poll before the
    launcher and the first poll inside it
  - rdram.bin: all 8 MB of N64 RAM at that moment (host word order, like the netplay core's dumps: rdiff.py reads it)
Reads memory only (no debugger). The dump is game memory: keep it out of git. Windows only. MP3's addresses.

From drwienerful's mario-party-netplay-handover (tools/memwatch.py), Copyright (C) 2026 drwienerful,
GPL-3.0-or-later. Adapted: the program is an argument, and the game's RAM is found here (his came from crashcatch.py,
which isn't in the handover): the block where osMemSize (0x318) says 8 MB. Not yet run on the engine.
"""
import ctypes
import ctypes.wintypes as wt
import json
import os
import re
import struct
import subprocess
import sys
import tempfile
import time

REGIONS = {'GwCommon': (0x800CC0C8, 0xA4), 'GwSystem': (0x800CD058, 0xA4), 'GwStory': (0x800D0308, 0x74),
           'GwPlayer': (0x800D1108, 0x118)}
OMOVLHISIDX, OMOVLHIS, LAUNCHER = 0x800A1768, 0x800D2010, 0x47
RDRAM_SIZE = 0x800000
k32 = ctypes.windll.kernel32 if os.name == 'nt' else None


class MBI(ctypes.Structure):
    _fields_ = [('BaseAddress', ctypes.c_uint64), ('AllocationBase', ctypes.c_uint64), ('AllocationProtect', wt.DWORD),
                ('PartitionId', wt.WORD), ('RegionSize', ctypes.c_uint64), ('State', wt.DWORD), ('Protect', wt.DWORD),
                ('Type', wt.DWORD), ('_pad', wt.DWORD)]


def read(hp, addr, size):
    buf = ctypes.create_string_buffer(size)
    got = ctypes.c_size_t()
    if not k32.ReadProcessMemory(hp, ctypes.c_void_p(addr), buf, size, ctypes.byref(got)) or got.value != size:
        return None
    return buf.raw


def find_rdram(hp):
    """The address of the game's RDRAM in its process: in a committed, writable block of 8 MB or more, where the
    word at 0x318 is 8 MB (osMemSize) and the one at 0x300 a TV type (0 to 2), as the runtime sets them at boot."""
    k32.VirtualQueryEx.argtypes = [wt.HANDLE, ctypes.c_void_p, ctypes.POINTER(MBI), ctypes.c_size_t]
    k32.VirtualQueryEx.restype = ctypes.c_size_t
    addr, mbi = 0, MBI()
    while addr < 1 << 47 and k32.VirtualQueryEx(hp, ctypes.c_void_p(addr), ctypes.byref(mbi), ctypes.sizeof(mbi)):
        if mbi.State == 0x1000 and mbi.Protect in (0x04, 0x40) and mbi.RegionSize >= RDRAM_SIZE:
            head = read(hp, mbi.BaseAddress, 0x1400)  # RDRAM may start a little into the block (a heap's header)
            for off in range(0, 0x1000, 16) if head else ():
                tv, size = struct.unpack_from('<I', head, off + 0x300)[0], struct.unpack_from('<I', head, off + 0x318)[0]
                if size == RDRAM_SIZE and tv in (0, 1, 2) and mbi.RegionSize >= off + RDRAM_SIZE:
                    return mbi.BaseAddress + off
        addr = mbi.BaseAddress + max(mbi.RegionSize, 0x1000)
    return None


def ovl_names(path):
    try:
        return re.findall(r'OVL_DEFINE\((\w+)\)', open(path).read())
    except (OSError, TypeError):
        return []


def n64(hp, rdram, vaddr, size):
    """Bytes at an N64 address, in N64 (big-endian) order. RDRAM words are host order, so byte a is at a ^ 3."""
    a0 = (vaddr - 0x80000000) & ~3
    a1 = (vaddr - 0x80000000 + size + 3) & ~3
    raw = read(hp, rdram + a0, a1 - a0)
    if raw is None:
        return None
    be = b''.join(raw[i:i + 4][::-1] for i in range(0, len(raw), 4))
    off = vaddr - 0x80000000 - a0
    return be[off:off + size]


def snapshot(hp, rdram):
    return {k: (n64(hp, rdram, a, s) or b'').hex() for k, (a, s) in REGIONS.items()}


def current_ovl(hp, rdram):
    idx = n64(hp, rdram, OMOVLHISIDX, 2)
    if not idx:
        return None
    i = struct.unpack('>h', idx)[0]
    if not 0 <= i < 12:
        return None
    rec = n64(hp, rdram, OMOVLHIS + 8 * i, 8)
    return struct.unpack('>ihh', rec) if rec else None


def main():
    args = sys.argv[1:]
    if '--help' in args or '--exe' not in args:
        sys.exit(__doc__)
    exe = os.path.abspath(args[args.index('--exe') + 1])
    pos = [a for i, a in enumerate(args) if not a.startswith('--') and (i == 0 or not args[i - 1].startswith('--'))]
    out = pos[0] if pos else os.path.join(tempfile.gettempdir(), 'mpnet-partystart-' + time.strftime('%Y%m%d-%H%M%S'))
    names = ovl_names(args[args.index('--ovl-table') + 1] if '--ovl-table' in args else None)
    proc = subprocess.Popen([exe], cwd=os.path.dirname(exe))
    hp = k32.OpenProcess(0x0410, False, proc.pid)  # QUERY_INFORMATION | VM_READ
    print('Game started; waiting for its RAM...')
    rdram = None
    while rdram is None and proc.poll() is None:
        time.sleep(0.5)
        rdram = find_rdram(hp)
    if rdram is None:
        sys.exit('game closed before its RAM was found')
    print('RAM found. Play normally; screen changes are listed below.')
    last, prev_snap, saved = None, None, False
    while proc.poll() is None:
        cur = current_ovl(hp, rdram)
        if cur and cur != last:
            ovl, ev, st = cur
            name = names[ovl] if 0 <= ovl < len(names) else '?'
            print(f'{time.strftime("%H:%M:%S")}  overlay {ovl:#04x} {name:<16} event {ev} stat {st:#x}', flush=True)
            if ovl == LAUNCHER and not saved:
                after = snapshot(hp, rdram)
                os.makedirs(out, exist_ok=True)
                json.dump(prev_snap, open(os.path.join(out, 'gw_before.json'), 'w'), indent=1)
                json.dump(after, open(os.path.join(out, 'gw_after.json'), 'w'), indent=1)
                data = b''
                for off in range(0, RDRAM_SIZE, 0x10000):
                    data += read(hp, rdram + off, 0x10000) or bytes(0x10000)
                open(os.path.join(out, 'rdram.bin'), 'wb').write(data)
                print('Party start recorded in', out, flush=True)
                saved = True
            last = cur
        prev_snap = snapshot(hp, rdram)
        time.sleep(0.004)
    print('Game closed.')


if __name__ == '__main__':
    main()
