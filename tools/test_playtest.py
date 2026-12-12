"""Regression checks for Protocol 76 playtest logs. Run with python -m unittest tools.test_playtest."""
import unittest

from tools.anim_compare import fx_audit
from tools.session_monitor import Metrics


class Playtest(unittest.TestCase):
    def test_native_error_panel(self):
        m = Metrics()
        m.consume("online", b"test: panel modal 1 title DEATH ERROR x1")
        self.assertEqual(m.summary()["native_error_panels"], 1)

    def test_native_access_fault(self):
        m = Metrics()
        m.consume("online", b"test: native access fault 443300")
        self.assertEqual(m.summary()["native_access_faults"], 1)

    def test_recovery(self):
        m = Metrics()
        for line in (b"guest fault 443300", b"recovery scene matched", b"recovery scene differed",
                     b"recovery hold ended after 608 ms", b"recovery hold ended after 421 ms",
                     b"recovery hold ended after broken"):
            m.consume("online", b"123 test: " + line)
        result = m.summary()
        self.assertEqual(result["native_access_faults"], 1)
        self.assertEqual(result["max_hold_ms"], 608)
        self.assertEqual(result["restored_scenes"], 1)
        self.assertEqual(result["recovery_mismatches"], 1)

    def test_playout(self):
        m = Metrics()
        for stamp, raw, delay, room in [(0, 20, 20, 1), (10, 44, 22, 1), (11, 90, 90, 2),
                                        (212, 20, 20, 2), (217, 20, 31, 2)]:
            m.consume("anim", f"E,{stamp * 1000},playout,{raw},{delay},{room}".encode())
        totals = m.summary()
        self.assertEqual(totals["playout_samples"], 5)
        self.assertEqual(totals["target_rewinds"], 1)
        self.assertEqual(totals["target_max_rewind_ms"], 14)
        self.assertEqual(totals["display_rewinds"], 1)
        self.assertEqual(totals["display_max_rewind_ms"], 6)

    def test_damage_identity(self):
        m = Metrics()

        def hit(serial=3, target=4, generation=1, hp=2, valid=1, shot=0, seat=2):
            line = f"D,100,2,55,0,{seat},{shot},12,{serial},{target},{generation},3,5,{hp},{valid}"
            m.consume("anim", line.encode())

        hit(hp=5)
        hit()
        self.assertEqual(m.counts["p2_melee_duplicate_damage"], 0)
        hit()
        hit(target=7)
        hit(generation=2)
        hit(serial=4)
        hit(seat=1)
        hit(shot=1, hp=-2)
        hit(shot=1, serial=4)
        hit(serial=0)
        hit(valid=0)
        self.assertEqual(m.counts["damage_unresolved"], 2)
        self.assertEqual(m.counts["p2_melee_repeat_calls"], 2)
        self.assertEqual(m.counts["p2_melee_duplicate_damage"], 1)
        self.assertEqual(m.counts["p2_shot_hp_lost"], 8)
        self.assertEqual(m.counts["p2_shot_duplicate_damage"], 0)
        self.assertEqual(m.counts["p1_melee_damage"], 1)
        for i in range(5, 5000):
            hit(serial=i)
        self.assertEqual(len(m.damage_keys), 4096)

    def test_send_gaps(self):
        m = Metrics()
        for stamp, epoch, seq in [(0, 4, 1), (249999, 4, 2), (500000, 4, 3),
                                  (2026000, 4, 4), (6000000, 5, 1)]:
            m.consume("anim", f"E,{stamp},input-send,{epoch},{seq},0".encode())
        self.assertEqual(m.summary()["input_gaps"], 2)
        self.assertEqual(m.summary()["input_gap_max_ms"], 1526)

    def test_input_echo(self):
        m = Metrics()
        for row in ("1000,input-send,2,4,0", "5000,input-echo,3,4,1",
                    "101000,input-echo,2,4,2", "150000,input-echo,2,4,3",
                    "200000,input-send,2,7,0", "401000,input-echo,2,7,8",
                    "402000,vote-audio,1,1,1", "403000,vote-audio,1,2,0"):
            m.consume("anim", ("E," + row).encode())
        result = m.summary()
        self.assertEqual(result["input_echoes"], 2)
        self.assertEqual(result["input_echo_p50_ms"], 100)
        self.assertEqual(result["input_echo_p95_ms"], 201)
        self.assertEqual(result["vote_mixer_accepted"], 1)
        self.assertEqual(result["vote_fallback_requested"], 1)
        for seq in range(1000):
            m.consume("anim", f"E,500000,input-send,4,{seq},0".encode())
        self.assertEqual(len(m.pending_inputs), 512)

    def test_effects(self):
        frame = dict(epoch=1, room=1, kind=1, sprite=7, layer=0, pass_layer=0,
                     x=50, y=10, angle=0, sx=256, sy=256, seq=42, captured=1, t=100)
        host = [frame, dict(frame, t=500, seq=43)]
        guest = [dict(frame, t=140), dict(frame, t=540), dict(frame, x=51, t=140)]
        result = fx_audit(host, guest, [], [], [], 40)
        self.assertEqual(result["unpaired_draws"], 1)
        self.assertEqual(result["unpaired_in_host_sequence"], 1)
        absent = fx_audit(host, [dict(frame, seq=44, t=550)], [], [], [], 40)
        self.assertEqual(absent["unpaired_no_host_sequence"], 1)
        self.assertEqual(absent["unpaired_in_host_sequence"], 0)
        self.assertEqual(result["draws_over_200ms"], 1)
        self.assertEqual(result["all_draw_offsets_ms"]["max"], 400)
        self.assertEqual(result["same_clock_draw_age_ms"]["max"], 440)
        legacy = fx_audit(host, [dict(frame, t=120, seq=None)], [], [], [], 40)
        self.assertIsNone(legacy["draws_over_200ms"])
        self.assertEqual(legacy["identity"], "legacy time estimate")
