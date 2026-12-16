import unittest
from tools.look_audit import compare


class Looks(unittest.TestCase):
    def test_same_identity_and_clock(self):
        h = 'QAlook,H,200000,4,2,5,3' + ',1'*19
        g = h.replace(',H,', ',G,')
        result = compare([h], [g, g[:-1]+'2', g.replace('200000', '400000'),
                               g.replace(',5,3,', ',5,4,')], 2)
        self.assertEqual(result, dict(pairs=2, tints_differ=1, outside_window=1, unknown_actor_samples=1))
        with self.assertRaises(ValueError):
            compare([h], [g], 1)

    def test_trader_refresh_clear_and_missing_actor(self):
        h = ['E,100,trader-queue,7,2,548', 'E,120,trader-queue,7,2,548',
             'E,130,trader-queue,7,2,512', 'E,200,trader-queue,7,2,699',
             'E,210,trader-queue,8,1,548', 'E,240,trader-queue,7,3,804']
        g = ['E,110,trader-receive,7,2,36', 'E,111,trader-draw,7,2,36',
             'E,140,trader-receive,7,2,0', 'E,150,trader-draw,7,2,36',
             'E,220,trader-receive,7,2,187', 'E,230,trader-draw,7,2,36',
             'E,240,trader-receive,8,2,36']
        self.assertEqual(compare(h, g, 2), dict(trader_icons=3, trader_drawn=1,
                         trader_stale_draws=2, trader_no_draw=1, trader_no_receipt=1,
                         trader_clears=1))

    def test_trader_vanishes_after_first_draw(self):
        h = ['E,100,trader-queue,7,2,548']
        g = ['E,200,trader-receive,7,2,36', 'E,300,trader-draw,7,2,36',
             'E,250300,trader-receive,7,2,36', 'E,500300,trader-receive,7,2,36']
        self.assertEqual(compare(h, g, 2)['trader_long_gap_us'], 500000)
        self.assertNotIn('trader_long_gap_us', compare(h, g[:2]+['E,3600000,trader-receive,7,2,36'], 2))
        g.insert(3, 'E,265000,trader-draw,7,2,36')
        self.assertNotIn('trader_long_gap_us', compare(h, g, 2))

    def test_label_match(self):
        host = ['E,100,skull-queued,7,2,3', 'E,103,skull-queued,7,2,4',
                'E,9000,skull-queued,7,2,3', 'E,9100,skull-queued,7,3,3']
        guest = ['E,101,skull-drawn,7,2,0', 'E,104,skull-received,7,2,90',
                 'E,9100,skull-received,7,2,90', 'E,9200,skull-drawn,7,2,1',
                 'E,9300,skull-drawn,7,2,2', 'E,9400,skull-drawn,7,3,1']
        self.assertEqual(compare(host, guest, 3), dict(queued=3, received=2, drawn=1))
