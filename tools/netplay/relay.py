"""A network emulator for netplay tests: a UDP relay that sits between copies of a game on one PC and makes their
traffic look like it crossed a bad network. Written fresh for the engine's player-emulating harness (tools/netplay/).

Each link is a port the relay listens on, standing in for one peer (the target). A copy is told to reach that peer at
the relay's port instead. Every sender seen on a link gets its own upstream socket toward the target, so the target
sees each player at an address of their own, as it would on the internet. Replies from the target go back the same
way. The relay never reads a packet: it works for any protocol over UDP.

What a link can do to its packets, each direction on its own (`Conditions`):
  delay_ms    added to every packet
  jitter_ms   a further 0..jitter_ms, uniform; packets still leave in the order they came (a queue, not a shuffle)
  loss        chance a packet is dropped
  dup         chance a packet is sent twice (the copy gets its own delay)
  spike_ms    now and then (every spike_every_s on average) the link stands still for up to this long, and what waited
              comes at once: Wi-Fi, a busy router, a busy PC
  reorder     chance a packet is held a further reorder_ms, so the ones after it overtake it
And per link:
  outages     (start, end) windows in seconds from the relay's start when the link carries nothing (a player dropping
              and coming back); set_down() does the same live, for a harness that drops a player at a frame
  nat_timeout the player behind a router: only the target may answer, and once the player has sent nothing for this
              many seconds the mapping is gone. An answer after that is dropped, and the player's next packet gets a new
              upstream port, the way a home router rebinds.

The random draws come from one seeded generator, in packet order, so a run's network can be replayed.

As a program, one or more links with the same conditions (a profile, or each knob):
  py -3 -I relay.py --link host=7101:127.0.0.1:7100 --profile bad --seed 7 --outage host=30-40 --nat host=15
Each link's line `relay: <name> <listen> -> <target>` is printed once it listens; stats as JSON every --stats seconds
and at exit (Ctrl+C).
"""
import argparse
import heapq
import json
import random
import selectors
import socket
import sys
import threading
import time
from dataclasses import dataclass, field, replace


def fine_timer():
    """Windows: waits to the millisecond, as netplay_emu's. A packet is let go when select() wakes, and Windows wakes it
    on the system's timer tick: 15.6 ms unless a process asks for 1 ms, and Windows 11 ignores that ask from a process
    with no visible window (this one) unless it also says the resolution matters to it. Without both, every delayed
    packet came up to a tick late: jitter the profile never asked for."""
    if sys.platform != "win32":
        return
    import ctypes

    class ThrottlingState(ctypes.Structure):  # PROCESS_POWER_THROTTLING_STATE
        _fields_ = [("Version", ctypes.c_ulong), ("ControlMask", ctypes.c_ulong), ("StateMask", ctypes.c_ulong)]

    # Version 1, PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION controlled and off; ProcessPowerThrottling is 4.
    state = ThrottlingState(1, 0x4, 0)
    k32 = ctypes.windll.kernel32
    k32.GetCurrentProcess.restype = ctypes.c_void_p
    k32.SetProcessInformation.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_void_p, ctypes.c_ulong]
    k32.SetProcessInformation(k32.GetCurrentProcess(), 4, ctypes.byref(state), ctypes.sizeof(state))
    ctypes.windll.winmm.timeBeginPeriod(1)


@dataclass(frozen=True)
class Conditions:
    delay_ms: float = 0.0
    jitter_ms: float = 0.0
    loss: float = 0.0
    dup: float = 0.0
    reorder: float = 0.0
    reorder_ms: float = 40.0
    spike_ms: float = 0.0
    spike_every_s: float = 3.0


# "bad" is what the harness's done-when means by bad network settings: a long way off, unsteady, and losing some.
PROFILES = {
    "clean": Conditions(),
    "lan": Conditions(delay_ms=1, jitter_ms=1),
    "good": Conditions(delay_ms=25, jitter_ms=5),
    "bad": Conditions(delay_ms=90, jitter_ms=40, loss=0.03, dup=0.01, reorder=0.02, reorder_ms=60),
    "awful": Conditions(delay_ms=180, jitter_ms=90, loss=0.10, dup=0.03, reorder=0.05, reorder_ms=120),
    # Two homes on good lines in one country, as measured between two (8 ms there and back, one trip in twelve over 25).
    "home": Conditions(delay_ms=3, jitter_ms=2, spike_ms=50, spike_every_s=2.5),
    # The lag table's (docs/netplay.md): one thing at a time. rttN: N ms there and back (half each way), steady.
    # jitterN and lossN: a 60 ms round trip with up to N ms more each way, or N% of packets lost each way.
    "rtt30": Conditions(delay_ms=15),
    "rtt60": Conditions(delay_ms=30),
    "rtt120": Conditions(delay_ms=60),
    "rtt200": Conditions(delay_ms=100),
    "jitter5": Conditions(delay_ms=30, jitter_ms=5),
    "jitter20": Conditions(delay_ms=30, jitter_ms=20),
    "jitter50": Conditions(delay_ms=30, jitter_ms=50),
    "loss1": Conditions(delay_ms=30, loss=0.01),
    "loss5": Conditions(delay_ms=30, loss=0.05),
}


@dataclass
class Link:
    name: str
    target: tuple
    listen_port: int = 0  # 0: the system picks one; Relay.port() says which
    to_target: Conditions = field(default_factory=Conditions)
    to_sender: Conditions | None = None  # None: the same as to_target
    outages: list = field(default_factory=list)  # [(start_s, end_s), ...] from the relay's start
    nat_timeout: float | None = None
    listen_host: str = "127.0.0.1"


STAT_KEYS = ("in", "out", "loss", "dup", "reorder", "spike", "outage", "nat", "stray")


class _Session:
    """One sender on one link: its upstream socket toward the target."""

    def __init__(self, link_state, sender, sock, now):
        self.link = link_state
        self.sender = sender
        self.sock = sock
        self.last_out = now
        self.closed = False
        self.last_due = {"to_target": 0.0, "to_sender": 0.0}
        self.next_spike = {"to_target": None, "to_sender": None}


class _LinkState:
    def __init__(self, link, sock):
        self.link = link
        self.sock = sock
        self.down = False
        self.sessions = {}  # sender address -> _Session
        self.stats = {d: dict.fromkeys(STAT_KEYS, 0) for d in ("to_target", "to_sender")}


def _udp_socket(host, port):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    if hasattr(socket, "SIO_UDP_CONNRESET"):
        # Windows: without this a send that met a closed port makes the socket's next recvfrom fail.
        s.ioctl(socket.SIO_UDP_CONNRESET, False)
    s.bind((host, port))
    s.setblocking(False)
    return s


class Relay:
    def __init__(self, links, seed=0, clock=time.monotonic):
        self._clock = clock
        self._rng = random.Random(seed)
        self._sel = selectors.DefaultSelector()
        self._queue = []  # (due, seq, sock, data, address, direction, link state, session)
        self._seq = 0
        self._links = {}
        self._lock = threading.Lock()
        self._stop = threading.Event()
        self._thread = None
        self._start = clock()
        for link in links:
            if link.name in self._links:
                raise ValueError(f"two links named {link.name!r}")
            state = _LinkState(link, _udp_socket(link.listen_host, link.listen_port))
            self._links[link.name] = state
            self._sel.register(state.sock, selectors.EVENT_READ, (state, None))

    # --- the harness's side ---

    def port(self, name):
        return self._links[name].sock.getsockname()[1]

    def address(self, name):
        return self._links[name].sock.getsockname()

    def set_down(self, name, down=True):
        self._links[name].down = down

    def stats(self):
        with self._lock:
            return {
                name: {
                    "sessions": sum(not s.closed for s in st.sessions.values()),
                    **{d: dict(c) for d, c in st.stats.items()},
                }
                for name, st in self._links.items()
            }

    def start(self):
        fine_timer()
        self._thread = threading.Thread(target=self.run, name="netplay-relay", daemon=True)
        self._thread.start()
        return self

    def stop(self):
        if self._stop.is_set():
            return
        self._stop.set()
        if self._thread:
            self._thread.join(5)
        for st in self._links.values():
            for s in st.sessions.values():
                if not s.closed:
                    s.sock.close()
            st.sock.close()
        self._sel.close()

    def __enter__(self):
        return self.start()

    def __exit__(self, *exc):
        self.stop()

    # --- the loop ---

    def run(self):
        while not self._stop.is_set():
            now = self._clock()
            timeout = 0.05
            if self._queue:
                timeout = min(timeout, max(0.0, self._queue[0][0] - now))
            for key, _ in self._sel.select(timeout):
                state, session = key.data
                self._drain(key.fileobj, state, session)
            self._deliver_due()

    def _is_out(self, state, now):
        if state.down:
            return True
        t = now - self._start
        return any(a <= t < b for a, b in state.link.outages)

    def _drain(self, sock, state, session):
        while True:
            try:
                data, address = sock.recvfrom(65536)
            except (BlockingIOError, InterruptedError):
                return
            except ConnectionResetError:
                continue
            except OSError:
                return
            with self._lock:
                if session is None:
                    self._from_sender(state, address, data)
                else:
                    self._from_target(state, session, address, data)

    def _session(self, state, sender, now):
        s = state.sessions.get(sender)
        if s is None or s.closed:
            sock = _udp_socket(state.link.listen_host, 0)
            s = _Session(state, sender, sock, now)
            state.sessions[sender] = s
            self._sel.register(sock, selectors.EVENT_READ, (state, s))
        return s

    def _from_sender(self, state, sender, data):
        now = self._clock()
        session = self._session(state, sender, now)
        session.last_out = now
        self._enqueue(state, session, "to_target", data, session.sock, tuple(state.link.target), now)

    def _from_target(self, state, session, address, data):
        now = self._clock()
        stats = state.stats["to_sender"]
        if address[:2] != tuple(state.link.target)[:2]:
            stats["stray"] += 1
            return
        nat = state.link.nat_timeout
        if nat is not None and now - session.last_out > nat:
            # The router forgot this player: the answer is lost, and the next packet out opens a new port.
            stats["in"] += 1
            stats["nat"] += 1
            self._sel.unregister(session.sock)
            session.sock.close()
            session.closed = True
            return
        self._enqueue(state, session, "to_sender", data, state.sock, session.sender, now)

    def _enqueue(self, state, session, direction, data, sock, address, now):
        link = state.link
        cond = link.to_target if direction == "to_target" or link.to_sender is None else link.to_sender
        stats = state.stats[direction]
        stats["in"] += 1
        if self._is_out(state, now):
            stats["outage"] += 1
            return
        rng = self._rng
        if cond.loss and rng.random() < cond.loss:
            stats["loss"] += 1
            return
        copies = 1
        if cond.dup and rng.random() < cond.dup:
            stats["dup"] += 1
            copies = 2
        for _ in range(copies):
            due = now + (cond.delay_ms + (rng.random() * cond.jitter_ms if cond.jitter_ms else 0.0)) / 1000.0
            if cond.spike_ms:
                if session.next_spike[direction] is None:
                    session.next_spike[direction] = now + rng.expovariate(1.0 / cond.spike_every_s)
                if now >= session.next_spike[direction]:
                    stats["spike"] += 1
                    session.next_spike[direction] = now + rng.expovariate(1.0 / cond.spike_every_s)
                    due += rng.uniform(0.3, 1.0) * cond.spike_ms / 1000.0  # those behind it wait for it (last_due)
            due = max(due, session.last_due[direction])
            if cond.reorder and rng.random() < cond.reorder:
                stats["reorder"] += 1
                due += cond.reorder_ms / 1000.0  # held back; the queue's order behind it is left as it was
            else:
                session.last_due[direction] = due
            self._seq += 1
            heapq.heappush(self._queue, (due, self._seq, sock, data, address, direction, state, session))

    def _deliver_due(self):
        now = self._clock()
        with self._lock:
            while self._queue and self._queue[0][0] <= now:
                _, _, sock, data, address, direction, state, session = heapq.heappop(self._queue)
                stats = state.stats[direction]
                if self._is_out(state, now):
                    stats["outage"] += 1  # in flight when the link went down
                    continue
                if session.closed and direction == "to_target":
                    continue
                try:
                    sock.sendto(data, address)
                    stats["out"] += 1
                except OSError:
                    pass


# --- as a program ---


def _parse_link(text):
    name, _, rest = text.partition("=")
    listen, host, port = rest.split(":")
    if not name or not host:
        raise argparse.ArgumentTypeError(f"--link wants name=listen_port:target_host:target_port, not {text!r}")
    return name, int(listen), (host, int(port))


def _parse_named(text, kind):
    name, _, value = text.partition("=")
    if not name or not value:
        raise argparse.ArgumentTypeError(f"wants name=value, not {text!r}")
    if kind == "outage":
        a, _, b = value.partition("-")
        return name, (float(a), float(b))
    return name, float(value)


def main(argv=None):
    p = argparse.ArgumentParser(description="UDP relay that emulates a bad network between netplay copies.")
    p.add_argument("--link", action="append", type=_parse_link, required=True, metavar="NAME=LISTEN:HOST:PORT")
    p.add_argument("--profile", choices=sorted(PROFILES), default="clean")
    for knob in ("delay_ms", "jitter_ms", "loss", "dup", "reorder", "reorder_ms", "spike_ms", "spike_every_s"):
        p.add_argument("--" + knob.replace("_", "-"), type=float, dest=knob, help=f"overrides the profile's {knob}")
    p.add_argument("--outage", action="append", default=[], type=lambda t: _parse_named(t, "outage"),
                   metavar="NAME=START-END", help="seconds from start the link carries nothing")
    p.add_argument("--nat", action="append", default=[], type=lambda t: _parse_named(t, "nat"),
                   metavar="NAME=SECONDS", help="the link's players are behind a router with this idle timeout")
    p.add_argument("--seed", type=int, default=0)
    p.add_argument("--stats", type=float, default=0, metavar="SECONDS", help="print stats this often (0: at exit)")
    a = p.parse_args(argv)

    cond = replace(PROFILES[a.profile], **{k: getattr(a, k) for k in Conditions.__dataclass_fields__
                                           if getattr(a, k) is not None})
    names = {n for n, _, _ in a.link}
    for n, _ in a.outage + a.nat:
        if n not in names:
            p.error(f"no link named {n!r}")
    links = [Link(name=n, target=t, listen_port=lp, to_target=cond,
                  outages=[w for m, w in a.outage if m == n],
                  nat_timeout=next((s for m, s in a.nat if m == n), None)) for n, lp, t in a.link]
    relay = Relay(links, seed=a.seed).start()
    for link in links:
        print(f"relay: {link.name} 127.0.0.1:{relay.port(link.name)} -> {link.target[0]}:{link.target[1]}", flush=True)
    try:
        while True:
            time.sleep(a.stats or 3600)
            if a.stats:
                print(json.dumps(relay.stats()), flush=True)
    except KeyboardInterrupt:
        pass
    finally:
        print(json.dumps(relay.stats()), flush=True)
        relay.stop()
    return 0


if __name__ == "__main__":
    sys.exit(main())
