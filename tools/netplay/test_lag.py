"""Tests of lag.py on made-up logs. Run: python -I tools/netplay/test_lag.py
Written for the engine's player-emulating harness.
"""
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # python -I leaves this folder off the path

import lag  # noqa: E402

FRAME_US = 16667


def write_log(path, frames=120, wait_us=12000, hitch_at=None, hitch_us=0, delay=3, restart_at=None):
    """A copy at 60 frames a second that waits wait_us inside the core every frame, and is late by hitch_us at
    frame hitch_at (and every frame after it, a frame being paced from the last)."""
    with open(path, 'w') as f:
        f.write('# netplay lag: seat 0 of 2\n')
        extra = 0
        for t in range(frames):
            if t == restart_at:
                f.write('restart\n')
            if t == hitch_at:
                extra += hitch_us
            asked = 1_000_000 + t * FRAME_US + extra
            f.write('%d %d %d %d\n' % (t, asked, asked + wait_us, delay))


class LagTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()

    def tearDown(self):
        self.dir.cleanup()

    def logs(self, *kwargs_per_copy):
        out = []
        for i, kw in enumerate(kwargs_per_copy):
            p = os.path.join(self.dir.name, 'lag%d.txt' % i)
            write_log(p, **kw)
            out.append(lag.load(p))
        return out

    def test_waiting_inside_a_frame_is_no_stall(self):
        # a copy that waits 12 ms in the core every frame but keeps 60 frames a second has no hitch
        m = lag.measure(self.logs({}, {}), fps=None)
        self.assertAlmostEqual(m['fps'], 60.0, delta=0.5)
        self.assertEqual(m['stalled_frames'], 0)
        self.assertEqual(m['stall_ms_per_min'], 0.0)
        self.assertEqual(m['core_wait_ms']['p50'], 12.0)
        self.assertEqual(m['delay_frames'], 3)

    def test_a_hitch(self):
        m = lag.measure(self.logs({'hitch_at': 50, 'hitch_us': 100_000}, {}), fps=60.0)
        self.assertEqual(m['stalled_frames'], 1)
        self.assertAlmostEqual(m['longest_stall_ms'], 100.0, delta=1.0)
        self.assertGreater(m['stall_ms_per_min'], 0.0)

    def test_input_to_screen(self):
        # frame t's pads (delay 3) are on screen when the last copy plays frame t + 3: 3 frames and the wait
        m = lag.measure(self.logs({}, {}), fps=60.0)
        self.assertAlmostEqual(m['input_to_screen_ms']['p50'], 3 * FRAME_US / 1000.0 + 12.0, delta=0.1)

    def test_upto_and_restart(self):
        m = lag.measure(self.logs({'restart_at': 60}, {}), fps=60.0, upto=40)
        self.assertEqual(m['restarts'], 1)
        self.assertEqual(m['stalled_frames'], 0)

    def test_a_copy_with_no_frames(self):
        m = lag.measure(self.logs({'frames': 0}, {}), fps=60.0)
        self.assertIn('error', m)


if __name__ == '__main__':
    unittest.main()
