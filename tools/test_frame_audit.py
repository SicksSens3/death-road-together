import unittest
from tools.frame_audit import analyze


class Frames(unittest.TestCase):
    @staticmethod
    def scan(values, dt=16):
        return analyze((i, i*dt, bytes([v])*16) for i, v in enumerate(values))

    def test_alternating_and_single(self):
        self.assertEqual(self.scan([10, 30, 10, 30, 10, 30])['alternating_runs'], [[1, 4]])
        r = self.scan([10, 10, 30, 10, 10])
        self.assertEqual((r['peaks'], r['alternating_runs']), (1, []))

    def test_cut_fade_motion_and_gaps(self):
        self.assertFalse(self.scan([5, 5, 155, 155, 130, 110, 90])['peaks'])
        self.assertEqual(self.scan([5, 30, 5], 150)['gaps'], 2)
        self.assertFalse(analyze([(1, 1, b'a'), (2, 2, b'z'), (4, 4, b'a')])['peaks'])
        self.assertFalse(analyze([(1, 1, b'az'), (2, 2, b'za'), (3, 3, b'az')])['peaks'])
