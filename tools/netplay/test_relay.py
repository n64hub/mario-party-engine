"""Tests of relay.py over real sockets on 127.0.0.1. Run: python -I tools/netplay/test_relay.py
"""
import os
import socket
import sys
import time
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # python -I leaves this folder off the path

from relay import Conditions, Link, Relay


def udp():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("127.0.0.1", 0))
    s.settimeout(1.0)
    return s


def recv_all(sock, wait=0.3):
    """Everything that arrives until nothing has for `wait` seconds: [(data, address, time)]."""
    got = []
    sock.settimeout(wait)
    while True:
        try:
            data, addr = sock.recvfrom(65536)
        except (socket.timeout, TimeoutError):
            return got
        got.append((data, addr, time.monotonic()))


class RelayTest(unittest.TestCase):
    def setUp(self):
        self.host = udp()
        self.sockets = [self.host]

    def tearDown(self):
        for s in self.sockets:
            s.close()

    def client(self):
        s = udp()
        self.sockets.append(s)
        return s

    def relay(self, seed=1, **link):
        link.setdefault("name", "host")
        link.setdefault("target", self.host.getsockname())
        r = Relay([Link(**link)], seed=seed).start()
        self.addCleanup(r.stop)
        return r, r.address("host")

    def test_both_ways_and_each_player_has_an_address_of_its_own(self):
        r, at = self.relay()
        a, b = self.client(), self.client()
        a.sendto(b"from a", at)
        data, seen_a = self.host.recvfrom(100)
        self.assertEqual(data, b"from a")
        self.assertNotEqual(seen_a, a.getsockname())  # the host sees the relay's port, not the player's
        b.sendto(b"from b", at)
        data, seen_b = self.host.recvfrom(100)
        self.assertEqual(data, b"from b")
        self.assertNotEqual(seen_a, seen_b)
        self.host.sendto(b"to a", seen_a)
        self.host.sendto(b"to b", seen_b)
        self.assertEqual(a.recvfrom(100), (b"to a", at))
        self.assertEqual(b.recvfrom(100), (b"to b", at))
        st = r.stats()["host"]
        self.assertEqual((st["sessions"], st["to_target"]["out"], st["to_sender"]["out"]), (2, 2, 2))

    def test_delay_each_way(self):
        _, at = self.relay(to_target=Conditions(delay_ms=80), to_sender=Conditions(delay_ms=40))
        a = self.client()
        t0 = time.monotonic()
        a.sendto(b"x", at)
        _, seen = self.host.recvfrom(100)
        t1 = time.monotonic()
        self.host.sendto(b"y", seen)
        a.recvfrom(100)
        t2 = time.monotonic()
        self.assertGreaterEqual(t1 - t0, 0.075)
        self.assertGreaterEqual(t2 - t1, 0.035)
        self.assertLess(t2 - t1, t1 - t0)

    def test_jitter_keeps_order(self):
        _, at = self.relay(to_target=Conditions(delay_ms=5, jitter_ms=50))
        a = self.client()
        for i in range(60):
            a.sendto(bytes([i]), at)
            time.sleep(0.002)
        got = [d[0] for d, _, _ in recv_all(self.host)]
        self.assertEqual(got, list(range(60)))

    def test_reorder_lets_later_packets_overtake_and_loses_none(self):
        r, at = self.relay(to_target=Conditions(reorder=0.3, reorder_ms=30))
        a = self.client()
        for i in range(60):
            a.sendto(bytes([i]), at)
            time.sleep(0.002)
        got = [d[0] for d, _, _ in recv_all(self.host)]
        self.assertEqual(sorted(got), list(range(60)))
        self.assertNotEqual(got, list(range(60)))
        self.assertGreater(r.stats()["host"]["to_target"]["reorder"], 0)

    def test_loss_and_dup_are_seeded(self):
        def run(seed):
            r, at = self.relay(seed=seed, to_target=Conditions(loss=0.3, dup=0.2))
            a = self.client()
            for i in range(100):
                a.sendto(bytes([i]), at)
                time.sleep(0.001)
            got = [d[0] for d, _, _ in recv_all(self.host)]
            r.stop()
            return got, r.stats()["host"]["to_target"]

        got, st = run(5)
        self.assertEqual(st["in"], 100)
        self.assertTrue(15 <= st["loss"] <= 45, st)
        self.assertEqual(len(got), 100 - st["loss"] + st["dup"])
        self.assertEqual(run(5)[0], got)  # the same seed, the same network
        self.assertNotEqual(run(6)[0], got)

    def test_set_down_drops_a_player_and_brings_them_back(self):
        r, at = self.relay()
        a = self.client()
        a.sendto(b"1", at)
        self.assertEqual(self.host.recvfrom(100)[0], b"1")
        r.set_down("host")
        a.sendto(b"2", at)
        self.assertEqual(recv_all(self.host, 0.15), [])
        r.set_down("host", False)
        a.sendto(b"3", at)
        self.assertEqual(self.host.recvfrom(100)[0], b"3")
        self.assertEqual(r.stats()["host"]["to_target"]["outage"], 1)

    def test_outage_window_also_drops_what_was_in_flight(self):
        r, at = self.relay(to_target=Conditions(delay_ms=100), outages=[(0.05, 0.2)])
        a = self.client()
        a.sendto(b"sent before, due during", at)  # due at ~0.1 s, inside the window
        time.sleep(0.25)
        a.sendto(b"after", at)
        got = [d for d, _, _ in recv_all(self.host)]
        self.assertEqual(got, [b"after"])
        self.assertEqual(r.stats()["host"]["to_target"]["outage"], 1)

    def test_behind_a_router_the_mapping_expires_and_rebinds(self):
        r, at = self.relay(nat_timeout=0.1)
        a = self.client()
        a.sendto(b"hello", at)
        _, mapped = self.host.recvfrom(100)
        self.host.sendto(b"in time", mapped)
        self.assertEqual(a.recvfrom(100)[0], b"in time")
        stranger = self.client()
        stranger.sendto(b"unasked", mapped)  # only the peer the player talks to gets through
        time.sleep(0.2)
        self.host.sendto(b"too late", mapped)
        self.assertEqual(recv_all(a, 0.15), [])
        a.sendto(b"again", at)
        data, remapped = self.host.recvfrom(100)
        self.assertEqual(data, b"again")
        self.assertNotEqual(remapped, mapped)
        st = r.stats()["host"]["to_sender"]
        self.assertEqual((st["nat"], st["stray"]), (1, 1))


if __name__ == "__main__":
    unittest.main()
