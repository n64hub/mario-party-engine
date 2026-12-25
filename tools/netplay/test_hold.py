"""Test of np_test.py's --hold: a game it stops sends nothing until it carries on. Run: python -I tools/netplay/test_hold.py

A stand-in game (this Python, sending a UDP packet every 10 ms) is stopped and continued the way np_test.py does it:
SIGSTOP/SIGCONT, or NtSuspendProcess/NtResumeProcess on Windows.
"""
import os
import socket
import subprocess
import sys
import time
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # python -I leaves this folder off the path

from np_test import hold_game, per_seat_holds, stop_at  # noqa: E402

SENDER = 'import socket, sys, time\n' \
         's = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)\n' \
         'while True:\n' \
         '    s.sendto(b"f", ("127.0.0.1", int(sys.argv[1])))\n' \
         '    time.sleep(0.01)\n'


def count(sock, secs):
    """Packets that arrive in the next `secs` seconds."""
    n, end = 0, time.monotonic() + secs
    while time.monotonic() < end:
        sock.settimeout(max(0.001, end - time.monotonic()))
        try:
            sock.recvfrom(64)
            n += 1
        except (socket.timeout, TimeoutError):
            pass
    return n


class HoldTest(unittest.TestCase):
    def test_a_held_game_sends_nothing_until_it_carries_on(self):
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        sock.bind(('127.0.0.1', 0))
        p = subprocess.Popen([sys.executable, '-I', '-c', SENDER, str(sock.getsockname()[1])])
        try:
            self.assertGreater(count(sock, 1.0), 10, 'the stand-in game never sent')
            hold_game(p, True)
            count(sock, 0.2)  # what was on its way already
            self.assertEqual(count(sock, 0.6), 0, 'a stopped game sent')
            hold_game(p, False)
            self.assertGreater(count(sock, 0.6), 10, 'the game did not carry on')
            hold_game(p, True)  # stopped as the run ends: np_test.py continues it, then closes it
            hold_game(p, False)
        finally:
            p.kill()
            p.wait(10)
            sock.close()
        hold_game(p, True)  # a game that has ended: nothing to stop, no error

    def test_a_copy_can_be_stopped_more_than_once(self):
        holds = per_seat_holds(['--hold', '1:190-193', '--hold', '0:240-242', '--hold', '1:300-306'])
        self.assertEqual(holds, {1: [(190, 193), (300, 306)], 0: [(240, 242)]})
        self.assertEqual([stop_at(holds[1], t) for t in (189.9, 190, 193, 300.5, 306)],
                         [None, (190, 193), None, (300, 306), None])


if __name__ == '__main__':
    unittest.main()
