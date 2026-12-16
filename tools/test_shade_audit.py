import unittest
from tools.shade_audit import compare


def row(side, at, life=1, camera=0, value=0):
    colour = f',{value},0,0,191' * 4
    return f'QAshade,{side},{at},1,0,2,{life},5,1,2,{camera},0{colour}'


class Shading(unittest.TestCase):
    def test_separate_passes_time_and_incarnation(self):
        host = [row('S', 10), row('H', 10), row('H', 250000)]
        guest = [row('T', 10), row('G', 10, value=30), row('G', 12),
                 row('G', 250000, life=2), row('G', 500000)]
        result = compare(host, guest)
        self.assertEqual(result['shadow_aligned']['exact_rgba'], 1)
        self.assertEqual(result['colour_aligned']['pairs'], 1)
        self.assertEqual(result['colour_aligned']['rgb_mae'], 10)
        self.assertFalse(compare(host, guest, start=20))

    def test_camera_and_state_boundaries(self):
        host = [row('H', 10), row('H', 250000)]
        guest = [row('G', 10, camera=13), row('G', 250000, camera=4)]
        self.assertEqual(list(compare(host, guest, stop=250000)), ['colour_offset'])
        self.assertEqual(list(compare(host, guest, start=250000)), ['colour_near'])
        with self.assertRaises(ValueError):
            compare(host, [row('G', 10, value=256)])
