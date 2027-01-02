"""Room codes end to end, between processes on this machine: a host and its guests (netplay_emu) find each other by
room code alone, through the room's mailbox (a stand-in for ntfy, mailbox_server.py) and the hole punch (two STUN
servers, stun_server.py), then play a match in step. Checks:

    match      a host and two guests by code: each guest's punch line reaches the host through the mailbox and back,
               both punch the host's room socket, and all three play the match with no mismatch, on sockets sealed
               under the room's key (udp.h), which drop every packet in the clear
    sealed     what the mailbox server was sent: notes on one topic that is not the code, no punch line or address in
               the clear, X-Firebase: no
    typo       a code with a typo is refused at once, saying so
    no-room    a good code nobody hosts: the guest gives up saying no room has that code
    versions   a guest whose host's game is older or newer is told which of the two must update, at once; a host
               posts an older guest a line that guest can read, with no IPv6 address in it
    relaunch   a host and a guest by code each hand the room's match to a new copy of the program (relaunch.h, as a
               game whose room is in its own menus starts again into the match), which play it on the same ports

    python -I tools/netplay/test_room_code.py --emu build/netplay [--frames 300] [--keep]
    python -I tools/netplay/test_room_code.py --emu build/netplay --real      over https://ntfy.sh and the public STUN
                                                                             servers, a host and one guest

Exit code 0 when all pass.
"""
import hashlib
import json
import os
import socket
import subprocess
import sys
import tempfile
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
failures = []


def check(cond, what):
    print(("  ok   " if cond else "  FAIL ") + what, flush=True)
    if not cond:
        failures.append(what)


def emu_path(arg):
    for name in ("netplay_emu.exe", "netplay_emu", "Release/netplay_emu.exe", "Debug/netplay_emu.exe"):
        p = os.path.join(arg, name)
        if os.path.isfile(p):
            return p
    if os.path.isfile(arg):
        return arg
    sys.exit(f"test_room_code: no netplay_emu in {arg}")


ALPHABET = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ"


def code_of(secret):
    """room_code_text (src/netplay/room_code.cpp): the 7-byte secret and a 4-bit check, 12 letters in threes of four."""
    v = int.from_bytes(secret, "big") << 4 | (hashlib.sha256(secret).digest()[0] & 15)
    c = "".join(ALPHABET[v >> (5 * (11 - i)) & 31] for i in range(12))
    return f"{c[0:4]}-{c[4:8]}-{c[8:12]}"


def read_code(code):
    """The secret, or None when the check fails (a typo)."""
    v = 0
    for ch in code.replace("-", ""):
        v = v << 5 | ALPHABET.index(ch)
    secret = (v >> 4).to_bytes(7, "big")
    return secret if hashlib.sha256(secret).digest()[0] & 15 == v & 15 else None


def a_typo(code):
    """The code with one letter changed, so that the check catches it."""
    for i, ch in enumerate(code):
        if ch == "-":
            continue
        for other in ALPHABET:
            t = code[:i] + other + code[i + 1:]
            if other != ch and read_code(t) is None:
                return t
    return None


def free_udp_port():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
    s.close()
    return port


class Proc:
    """A process whose stdout and stderr are read on threads, line by line."""

    def __init__(self, name, cmd, env, log_dir):
        self.name = name
        self.lines = []
        self.err = open(os.path.join(log_dir, name + ".log"), "w", encoding="utf-8")
        self.p = subprocess.Popen(cmd, env=env, stdout=subprocess.PIPE, stderr=self.err, text=True, encoding="utf-8")
        self.t = threading.Thread(target=self._read, daemon=True)
        self.t.start()

    def _read(self):
        for line in self.p.stdout:
            self.lines.append(line.rstrip("\n"))

    def wait_line(self, prefix, seconds):
        until = time.monotonic() + seconds
        while time.monotonic() < until:
            for line in list(self.lines):
                if line.startswith(prefix):
                    return line
            if self.p.poll() is not None and not self.t.is_alive():
                break
            time.sleep(0.05)
        return None

    def result(self, seconds):
        try:
            self.p.wait(timeout=seconds)
        except subprocess.TimeoutExpired:
            self.p.kill()
            self.p.wait()
        self.t.join(2)
        self.err.close()
        for line in reversed(self.lines):
            try:
                return self.p.returncode, json.loads(line)
            except ValueError:
                pass
        return self.p.returncode, {}

    def stop(self):
        if self.p.poll() is None:
            self.p.kill()
            self.p.wait()
        if not self.err.closed:
            self.err.close()


def start_server(name, cmd, ready, log_dir):
    p = Proc(name, [sys.executable, "-I"] + cmd, os.environ.copy(), log_dir)
    line = p.wait_line(ready, 10)
    if not line:
        p.stop()
        sys.exit(f"test_room_code: {name} did not start")
    return p, line


def play(emu, env, guests, frames, log_dir, seconds, extra=(), tag=""):
    """A host by code and `guests` guests joining with the code it prints: their exit codes and result lines."""
    host = Proc(tag + "host", [emu, "--host-code", "--room-players", str(guests + 1), "--name", "Host",
                               "--room-seconds", str(seconds), "--frames", str(frames), *extra], env, log_dir)
    line = host.wait_line("{\"code\"", 30)
    if not line:
        code, res = host.result(5)
        return None, [(code, res)]
    code = json.loads(line)["code"]
    joined = [Proc(f"{tag}guest{i + 1}", [emu, "--join-code", code, "--name", f"Guest {i + 1}", "--room-seconds",
                                          str(seconds), "--frames", str(frames), *extra], env, log_dir)
              for i in range(guests)]
    out = [host.result(seconds + 60)] + [g.result(seconds + 60) for g in joined]
    return code, out


def test_match(emu, env, frames, log_dir, guests, seconds, local=True):
    """The match, and the room codes it took: one a match, none when the host made none."""
    print(f"match: a host and {guests} guest(s) by room code, {frames} frames", flush=True)
    code, out = play(emu, env, guests, frames, log_dir, seconds)
    check(code is not None, f"the host made a room code ({code}) and posted its line"
          if code else f"the host made a room code: {out[0][1]}")
    if code is None:
        return []
    codes, pings = [code], []
    for i, (rc, res) in enumerate(out):
        who = "host" if i == 0 else f"guest {i}"
        check(rc == 0 and res.get("played") == frames,
              f"{who} played {res.get('played')}/{frames} frames (exit {rc}){'' if rc == 0 else ': ' + str(res)}")
        check(res.get("mismatches") == 0, f"{who}: {res.get('mismatches')} mismatches")
        check(res.get("sealed") is True, f"{who}: the match's packets are sealed")
        pings.append(res.get("ping_ms", 999))
    seats = sorted(res.get("seat", -1) for _, res in out)
    check(seats == list(range(guests + 1)), f"seats {seats}")
    # One machine: a ping of 100 ms or more is the room's start holding up the match's first pings (448 ms once). It is
    # measured only as the match starts, so a busy machine's own hitch reads the same (103 ms on a CI runner): one more
    # match tells them apart.
    if local and max(pings) >= 100:
        print(f"  pings {pings} ms: one more match, for the ping alone", flush=True)
        again, out = play(emu, env, guests, frames, log_dir, seconds, tag="ping-")
        codes.append(again or "")
        pings = [res.get("ping_ms", 999) for _, res in out]
    if local:
        check(max(pings) < 100, f"pings {pings} ms")
    return codes


def test_relaunch(emu, env, frames, log_dir):
    print(f"relaunch: a host and a guest by room code, each match played by a new copy, {frames} frames", flush=True)
    code, out = play(emu, env, 1, frames, log_dir, 60, extra=("--relaunch",), tag="relaunch-")
    check(code is not None, "the host made a room code")
    if code is None:
        return
    for i, (rc, res) in enumerate(out):
        who = "host" if i == 0 else "guest"
        check(res.get("relaunched") is True, f"{who}: the match was played by a new copy ({res})")
        check(res.get("sealed") is True, f"{who}: the new copy's packets are sealed")
        check(rc == 0 and res.get("played") == frames, f"{who} played {res.get('played')}/{frames} frames (exit {rc})")
        check(res.get("mismatches") == 0, f"{who}: {res.get('mismatches')} mismatches")


def test_sealed(log_path, codes):
    print("sealed: what the mailbox server was sent", flush=True)
    posts = [json.loads(line) for line in open(log_path, encoding="utf-8")] if os.path.exists(log_path) else []
    topics = {p["topic"] for p in posts}
    check(len(posts) >= 3, f"{len(posts)} notes posted (the host's line, and each guest's)")
    check(len(topics) == len(codes), f"all on one topic a room: {sorted(topics)}")
    plain = [c.replace("-", "").lower() for c in codes]
    check(all(c not in t.lower() and t.startswith("mpnet-") for t in topics for c in plain), "no topic is a code")
    leaked = [p["body"] for p in posts if "mpp" in p["body"] or "127.0.0.1" in p["body"] or " " in p["body"]]
    check(not leaked, f"no note in the clear ({len(leaked)} were)")
    check(all(p["headers"].get("X-Firebase", "").lower() == "no" for p in posts), "every note says X-Firebase: no")


def test_refused(emu, env, code, expect, log_dir, what):
    print(f"{what}: joining {code}", flush=True)
    t0 = time.monotonic()
    g = Proc(what, [emu, "--join-code", code, "--room-seconds", "8", "--frames", "10"], env, log_dir)
    rc, res = g.result(40)
    took = time.monotonic() - t0
    room = res.get("room", "")
    # 1 is the refusal's own exit code: a guest that crashed on its way out has another, and its text is lost
    check(rc == 1 and expect.lower() in room.lower(), f"refused, saying \"{room}\" (exit {rc}, {took:.1f} s)")
    return took


def note(emu, env, code, text, log_dir, name, answer=None):
    """Puts a note in the room's mailbox as another copy of the game would; the answer to it, when one is wanted."""
    p = Proc(name, [emu, "--note", code, text] + (["--answer", answer] if answer else []), env, log_dir)
    rc, res = p.result(20)
    return res.get("note", "") if rc == 0 else None


def test_versions(emu, env, log_dir):
    for version, says in ((1, "older version than yours"), (2, "older version than yours"), (4, "newer version than yours")):
        code = code_of(os.urandom(7))
        line = f"h mpp{version} 0123456789abcdef cone 127.0.0.1:9"
        check(note(emu, env, code, line, log_dir, f"note{version}") is not None, f"a host's version {version} line")
        took = test_refused(emu, env, code, says, log_dir, f"version-{version}-host")
        check(took < 7, "at once")  # not after the 8 s a host's line may take here
    print("version-1-guest: a room gets an older guest's line", flush=True)
    host = Proc("version-host", [emu, "--host-code", "--room-seconds", "12", "--frames", "10"],
                {**env, "MPNET_IPV6": "::1"}, log_dir)
    try:
        line = host.wait_line('{"code"', 30)
        check(line is not None, "the host made a room code")
        if line:
            got = note(emu, env, json.loads(line)["code"], "g mpp1 00000000000000aa cone 127.0.0.1:9", log_dir,
                       "note-guest", answer="h mpp1 ")
            check(bool(got) and "127.0.0.1:" in got and "[" not in got, f"it is answered with one it can read: {got}")
    finally:
        host.stop()


def main():
    args = sys.argv[1:]

    def opt(name, default=None):
        return args[args.index(name) + 1] if name in args else default

    emu = emu_path(opt("--emu", "build/netplay"))
    frames = int(opt("--frames", "300"))
    real = "--real" in args
    log_dir = tempfile.mkdtemp(prefix="room_code_")
    env = os.environ.copy()
    servers = []
    try:
        if real:
            env.pop("MPNET_MAILBOX", None)
            env.pop("MPNET_STUN", None)
            print("over https://ntfy.sh and the public STUN servers", flush=True)
            test_match(emu, env, frames, log_dir, 1, 90, local=False)
        else:
            post_log = os.path.join(log_dir, "posts.jsonl")
            mb, line = start_server("mailbox", [os.path.join(HERE, "mailbox_server.py"), "--log", post_log],
                                    "mailbox_server:", log_dir)
            servers.append(mb)
            stun = []
            for i in range(2):
                port = free_udp_port()
                s, _ = start_server(f"stun{i + 1}", [os.path.join(HERE, "stun_server.py"), "127.0.0.1", str(port)],
                                    "stun_server:", log_dir)
                servers.append(s)
                stun.append(f"127.0.0.1:{port}")
            env["MPNET_MAILBOX"] = line.split()[-1]
            env["MPNET_STUN"] = ",".join(stun)
            env["MPNET_UPNP"] = "0"  # no asking this network's router
            codes = test_match(emu, env, frames, log_dir, 2, 60)
            if codes:
                code = codes[0]
                test_sealed(post_log, codes)
                check(read_code(code) is not None and code_of(read_code(code)) == code,
                      "the host's code is read back here as room_code.cpp writes it")
                # The host's code with one letter changed: the check catches it, and nothing is sent.
                test_refused(emu, env, a_typo(code), "mistake", log_dir, "typo")
                # A good code nobody hosts.
                took = test_refused(emu, env, code_of(os.urandom(7)), "no room", log_dir, "no-room")
                check(took < 30, "the guest gave up within the wait for the host's line")
            test_versions(emu, env, log_dir)
            test_relaunch(emu, env, frames, log_dir)
    finally:
        for s in servers:
            s.stop()
    if "--keep" in args or failures:
        print(f"logs: {log_dir}")
    print("all passed" if not failures else f"{len(failures)} failed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
