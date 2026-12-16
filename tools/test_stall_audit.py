import tempfile
import unittest
from pathlib import Path
from tools import stall_audit as audit


class Stalls(unittest.TestCase):
    def test_common_window(self):
        self.assertEqual(list(audit.intervals([50, 50, 40, 70, 81], 15)), [(50, 70)])
        self.assertEqual(list(audit.common([[(0, 140)], [(10, 75), (95, 160)]], 50)), [(10, 75)])
        self.assertFalse(list(audit.common([[(0, 300)], [(0, 120)], [(180, 300)]], 100)))

    def test_coverage(self):
        with tempfile.TemporaryDirectory() as root:
            path = Path(root)
            self.assertFalse(audit.review(path, 2)['available'])
            for seat in range(1, 5):
                shift = 10000 * seat
                (path/f'anim_log_p{seat}.csv').write_text(f'E,{shift},start\nE,{shift+420000},end\n')
            self.assertIsNone(audit.review(path, 4)['largest'][0]['witness_max_ms'])
            (path/'timing.csv').write_text('qpc_us\n0\n30000\n430000\n480000\n')
            result = audit.review(path, 4)
            self.assertEqual(result['count'], 1)
            self.assertEqual(result['largest'][0]['duration_ms'], 390)
            self.assertEqual(result['largest'][0]['witness_max_ms'], 400)
            (path/'anim_log_p4.csv').write_text('E,0,start\nE,10000,end\n')
            self.assertEqual(audit.review(path, 4)['count'], 0)
            (path/'anim_log_p4.csv').write_text('E,0,start\nE,0,dupe\nE,partial\n')
            self.assertFalse(audit.review(path, 4)['available'])
