"""Regression checks for timestamp joins in the disposable QA analyzer."""
import tempfile
import unittest
from pathlib import Path

from tools.latency_trace import stages


class TraceTests(unittest.TestCase):
    def analyze(self, host, guest):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            for i, rows in enumerate((host, guest), 1):
                (folder / f'anim_log_p{i}.csv').write_text(rows, encoding='ascii')
            return stages(folder)

    def test_fx(self):
        host = ('X,H,1000,1,2,30,111,0,2,20,1\n'
                'X,H,1100,1,2,30,111,1,2,10,1\n'
                'X,H,1500,1,2,30,111,0,2,20,2\n')
        guest = ('X,G,101000,1,2,30,111,0,2,20,1\n'
                 'X,G,102000,1,2,30,111,1,2,10,1\n'
                 'X,G,103000,1,1,30,111,1,2,10,-1\n'
                 'X,P,110000,1,2,30,111,3,2,30,8\n'
                 'F,G,111000,1,2,4,13,0,1,0,0,0,1,1,0,0,1,30\n'
                 'F,G,114000,1,2,4,13,0,1,0,0,0,1,1,0,0,1,30\n')
        r = self.analyze(host, guest)
        self.assertEqual(r['other_room'], 1)
        self.assertEqual(r['accepted'], 2)
        self.assertEqual(r['sent'], 2)
        self.assertEqual(r['receive_draw']['median'], 10)
        self.assertEqual(r['drawn_sequences'], 1)
        self.assertEqual(r['unmatched'], 0)
        self.assertEqual(r['assembled'], 1)
        self.assertEqual(r['assembled_undrawn'], 0)
        self.assertEqual(r['drawn_send_receive']['median'], 100)
        self.assertEqual(r['drawn_receive_draw']['median'], 10)

    def test_paired_latency(self):
        host = ('X,H,1000,1,2,30,111,1,2,20,1\n'
                'X,H,1200,1,2,31,112,0,1,20,1\n')
        guest = ('X,G,211000,1,2,30,111,1,2,20,1\n'
                 'X,G,215000,1,2,31,112,0,1,20,1\n'
                 'F,G,217000,1,2,4,13,0,1,0,0,0,1,1,0,0,1,31\n')
        r = self.analyze(host, guest)
        self.assertEqual(r['incomplete'], 1)
        self.assertEqual(r['never_drawn'], 1)
        self.assertEqual(r['drawn_send_receive']['n'], 1)
        self.assertEqual(r['drawn_over_200_before_receive'], 1)
        self.assertEqual(r['drawn_receive_draw']['median'], 2)

    def test_camera_and_bursts(self):
        r = self.analyze('', 'X,G,1000,1,0,2,12,0,1,1,1\n'
                             'C,G,1600,1,2,0,0,100,100,1,1\n'
                             'X,G,3000,1,2,3,13,0,1,1,1\n'
                             'X,G,3200,1,2,4,14,0,1,1,1\n'
                             'C,G,60000,1,0,0,0,100,100,1,1\n')
        self.assertEqual(r['undrawn_other_preview'], 1)
        self.assertEqual(r['undrawn_burst'], 1)
        self.assertEqual(r['undrawn_unclassified'], 1)

    def test_reconnect(self):
        r = self.analyze('E,2000,input-arrive,1,5,1\n',
                         'E,1000,input-send,1,5,0\nE,7000,input-send,1,5,0\n')
        self.assertEqual(r['reused_inputs'], 1)
        self.assertEqual(r['send_arrive'], {})

    def test_not_drawn(self):
        r = self.analyze('', 'X,G,9000,1,4,33,90,0,1,1,1\nX,G,9100,1,4,34,91,0,1,0,1\n')
        self.assertEqual(r['never_drawn'], 1)
        self.assertEqual(r['never_sampled'], 1)

    def test_guest_window_out_of_order(self):
        r = self.analyze('E,2000,input-arrive,1,5,1\nE,4000,input-arrive,1,5,3\n',
                         'G,100,1,100,1,3,0,0\nE,1000,input-send,1,5,0\n')
        self.assertEqual(r['seat'], 3)
        self.assertEqual(r['send_arrive']['median'], 3)
