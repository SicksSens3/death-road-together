"""Regression checks for timestamp joins in the disposable QA analyzer."""
import tempfile
import unittest
from pathlib import Path

from tools.latency_trace import stages


class TraceTests(unittest.TestCase):
    def test_live(self):
        from tools.session_monitor import Monitor
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root/'online.log').write_bytes(b"DEATH ERROR\n")
            path = root / "session-timing.csv"
            path.write_bytes(b"E,1000,input-send,7,1,0\nE,90000,input-echo,7,1,0\n"
                             b"E,91000,input-echo,7,1,0\nE,1000,playout,40,40,1\n"
                             b"E,17000,playout,40,40,1\nE,81000,playout,40,40,1\n"
                             b"E,900000,playout,40,40,2\nE,910000,own-reconcile,212,1,2\n"
                             b"S,910000,3000,5000,0,0,0,0,0,0,48\nE,920000,input-send,7,")
            monitor = Monitor(root, live=True)
            values = monitor.read()
            self.assertEqual(values['input_echo_p95_ms'], 89)
            self.assertEqual(values['input_echoes'], 1)
            self.assertEqual(values['playout_interval_p95_ms'], 64)
            self.assertEqual(values['playout_gaps_50ms'], 1)
            self.assertEqual(values['reconcile_p95_px'], 2.12)
            self.assertEqual(values['peak_transport_ping_ms'], 48)
            self.assertNotIn('native_error_panels', values)
            self.assertEqual(monitor.read(), values)
            with path.open('ab') as stream:
                stream.write(b"2,0\n")
            self.assertEqual(monitor.read()['input_sends'], 2)
            path.write_bytes(b"E,1,input-send,0,0,0\n")
            self.assertEqual(monitor.read(), {'input_sends': 1})

    def analyze(self, host, guest):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            for i, rows in enumerate((host, guest), 1):
                (folder / f'anim_log_p{i}.csv').write_text(rows, encoding='ascii')
            return stages(folder)

    def test_unmeasured_residual_is_distinct_from_zero(self):
        stats = self.analyze('', 'E,1000,view-correction,1000,0,0\nE,2000,view-correction,1000,0,1\n'
                             'E,3000,view-correction,1000,0,227\n')
        self.assertEqual(stats['residual_px'], dict(n=2, median=0, p95=0, peak=2.26))

    def test_reset_keeps_press_reuse_and_acknowledgement_separate(self):
        stats = self.analyze('', 'E,1000,action-open,24,34,1\n'
                             'E,2000,action-interrupted,24,34,1\n'
                             'E,2001,action-interrupted,24,34,1\n'
                             'E,2050,action-close,24,1,34\n'
                             'E,5500000,action-open,25,34,1\n'
                             'E,5550000,action-close,25,1,34\n')
        self.assertEqual(stats['actions_interrupted'], 1)
        self.assertEqual(stats['actions_pending'], 0)
        self.assertEqual(stats['action_outcomes'], {'1': 1})
        self.assertEqual(stats['action_ack_ms']['median'], 50)
        for marker in ('999,action-interrupted,24,34', '2000,action-interrupted,24,35',
                       '2000,action-interrupted,25,34'):
            stats = self.analyze('', f'E,1000,action-open,24,34,1\nE,{marker},1\n')
            self.assertEqual(stats['actions_pending'], 1)
            self.assertEqual(stats['actions_interrupted'], 0)

    def test_vote_can_delay_expiration_beyond_ack_window(self):
        stats = self.analyze('', 'E,1000,action-open,1,2,1\n'
                             'E,15067958,action-close,1,2,2\n'
                             'E,15067959,action-close,1,2,2\n'
                             'E,15201000,action-open,2,3,1\n'
                             'E,15250644,action-close,2,0,3\n')
        self.assertEqual(stats['action_outcomes'], {'2':1, '0':1})
        self.assertEqual(stats['actions_pending'], 0)
        self.assertEqual(stats['action_ack_ms']['n'], 1)

    def test_bad_expiry_and_late_acceptance_still_need_review(self):
        stats = self.analyze('', 'E,1000,action-open,1,2,1\n'
                             'E,999,action-close,1,2,2\n'
                             'E,15067958,action-close,1,2,3\n'
                             'E,15067959,action-close,1,1,2\n'
                             'E,15067960,action-close,1,9,2\n')
        self.assertEqual(stats['action_outcomes'], {})
        self.assertEqual(stats['actions_pending'], 1)

    def test_new_action_lifetime_and_wrapped_press(self):
        stats = self.analyze('', 'E,1000,action-open,1,1,1\nE,2500,local-cue,1,1,1\n'
                             'E,15000,local-cue,1,1,14\nE,91000,action-close,1,1,1\n'
                             'E,92000,action-close,1,1,1\nE,120000,action-open,256,1,1\n'
                             'E,125000,local-cue,1,1,5\nE,2200000,action-close,256,2,1\n')
        self.assertEqual(stats['action_outcomes'],{'1':1,'2':1})
        self.assertEqual(stats['first_cue_ms']['n'],2)
        self.assertEqual(stats['first_cue_ms']['peak'],5)
        self.assertEqual(stats['action_ack_ms']['n'],1)
        self.assertEqual(stats['actions_pending'],0)

    def test_sampled_tick_uses_exact_record_and_counts_missing(self):
        from collections import Counter
        from types import SimpleNamespace
        from tools.latency_trace import pose_pair
        host = SimpleNamespace(tick=[10, 11, 13, 13, 15], f={'attack22c':[41, 40, 38, 38, 0]})
        result = Counter()
        for tick, old, new in [(10, 42, 41), (11, 42, 40), (12, 1, 1), (13, 38, 38), (15, 3, 0)]:
            pose_pair(host, tick, old, new, result)
        self.assertEqual(result['samples'], 2)
        self.assertEqual((result['before'], result['after']), (1, 2))
        self.assertEqual((result['exact_before'], result['exact_after']), (0, 2))
        self.assertEqual(result['missing_tick'], 2)
        self.assertEqual((result['idle_before'], result['idle_after']), (1, 0))

    def test_stationary_tick_comparison_does_not_require_position_fit(self):
        from tools.anim_compare import FIELDS
        from tools.latency_trace import paired_attacks
        from tools.endurance import playback_flags
        columns = ['side','t_us','tick','id','kind','seat','src','x','y'] + list(FIELDS)
        columns += ['unused'+str(i) for i in range(len(columns),40)]
        columns += ['epoch','room','generation','pet_bank']
        self.assertEqual((columns[26], columns[42]), ('attack22c','generation'))

        def actor(side, t, tick):
            values = dict(side=side, t_us=t, tick=tick, id=3, kind=2, seat=-1, src=2, x=20, y=12,
                          attack22c=6, epoch=1, room=0, generation=7)
            return ','.join(str(values.get(k, 0)) for k in columns)+'\n'

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            header = ','.join(columns)+'\n'
            (root/'anim_log_p1.csv').write_text(header+actor('H',100000,12))
            guest = root/'anim_log_p2.csv'
            guest.write_text(header+'E,149990,z-tick,3,12,7\nE,149995,z-body,3,3,6\n'+actor('G',150000,14)+
                             'E,170000,z-tick,3,13,7\n'+actor('G',170010,15))
            result = paired_attacks(root)
            self.assertNotIn('actor', result)
            self.assertEqual(result['pose_age_ms']['all']['median'], 50)
            self.assertEqual(result['pose']['exact_after'], 1)
            self.assertEqual(result['pose']['active_past_host_epoch_trace'], 1)
            self.assertIn('pose_coverage_review', playback_flags({},result['pose'],1))
            guest.write_text(header+actor('G',160000,15))
            proof = paired_attacks(root)['pose']
            self.assertEqual(proof['unmarked_active_draw'], 1)
            self.assertNotIn('samples', proof)
            # A live fade still counts. Only a fresh matching game-over
            # frame can remove a draw from the live comparison.
            guest.write_text(header+'E,149970,guest-view-state,1,0,1\nE,149990,z-tick,3,12,7\n'+
                             actor('G',150000,14)+'E,160000,guest-view-state,1,0,2\n'+
                             actor('G',160010,15)+actor('G',260010,16)+
                             'E,270000,guest-view-state,1,1,2\n'+actor('G',270010,17)+
                             'E,280000,guest-view-state,1,0,2\nE,290000,guest-view-state,1,0,0\n'+
                             actor('G',290010,18))
            graded = paired_attacks(root)
            self.assertEqual(graded['view_states'], dict(live_frames=1, fade_frames=1, backdrop_frames=3,
                                                         backdrop_zombies=1, backdrop_active=1))
            self.assertEqual(graded['pose']['guest_draws'], 4)
            self.assertEqual(graded['pose']['exact_after'], 1)
            self.assertEqual(graded['pose']['unmarked_active_draw'], 3)
            self.assertIn('pose_coverage_review', playback_flags({},graded['pose'],1))

    def test_position_fit_miss_requires_an_exact_reference(self):
        from collections import Counter
        from types import SimpleNamespace
        from tools.latency_trace import fit_observation
        host = SimpleNamespace(f={'attack22c':[10, 6, 4]})
        result = Counter()
        for ref in [1, 2, None]:
            fit_observation(result, host, 0, ref, 10, 6)
        self.assertEqual(result['lost'], 3)
        self.assertEqual(result['lost_exact_pose'], 1)
        self.assertEqual(result['lost_unverified'], 1)
        self.assertEqual(result['lost_mismatch'], 1)
        self.assertEqual(result['no_reference'], 1)

    def test_restart_and_idle_need_a_unique_previous_tick(self):
        from collections import Counter
        from types import SimpleNamespace
        from tools.latency_trace import pose_pair
        track = SimpleNamespace(tick=[1, 2, 3, 4, 4, 5, 7], f={'attack22c':[31, 60, 0, 2, 2, 1, 0]})
        result = Counter()
        for tick, drawn in [(2, 31), (3, 60), (5, 2), (7, 1), (8, 1)]:
            pose_pair(track, tick, 0, drawn, result)
        self.assertEqual(result['draw_mismatch'], 4)
        self.assertEqual(result['matches_previous_tick'], 2)
        self.assertEqual(result['idle_after'], 2)
        self.assertEqual(result['missing_tick'], 1)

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

    def test_effect_lifetimes(self):
        r = self.analyze('', 'X,G,1000,1,0,7,12,0,1,1,1\n'
                             'W,1,0,7,12,12,3\n'
                             'C,G,1100,1,0,0,0,100,100,1,0\n'
                             'C,G,17000,1,1,0,0,100,100,1,1\n'
                             'X,G,20000,1,1,65535,13,0,1,1,1\n'
                             'W,1,1,65535,13,12,3\n'
                             'C,G,20500,1,1,0,0,100,100,1,0\n'
                             'X,G,36000,1,1,0,14,0,1,1,1\n'
                             'W,1,1,0,14,12,3\n'
                             'X,P,37000,1,1,0,14,1,1,1,8\n'
                             'Y,37100,1,1,0,12,3\n'
                             'F,G,37100,1,1,4,13,0,1,0,0,0,1,1,0,0,1,0\n'
                             'X,G,44000,1,1,1,15,0,1,1,1\n'
                             'W,1,1,1,15,52,5\n'
                             'C,G,90000,1,1,0,0,100,100,1,0\n')
        self.assertEqual(r['undrawn_transition'], 1)
        self.assertEqual(r['undrawn_newer_selection'], 1)
        self.assertEqual(r['undrawn_unselected_past_40ms'], 1)
        self.assertEqual(r['undrawn_unknown'], 0)
        self.assertEqual(r['sprite_events'], 3)
        self.assertEqual(r['smoke_events'], 1)
        self.assertEqual(r['unseen_smoke'], 1)
        self.assertEqual(r['unseen_smoke_burst'], 0)
        self.assertEqual(r['unseen_events'], 2)
        self.assertEqual(r['short_events'], 2)
        self.assertEqual(r['unseen_short_away'], 1)
        self.assertEqual(r['unseen_short_other'], 0)

    def test_spectator_switch_is_not_an_input_seat_change(self):
        guest = ('G,100,1,100,1,3,0,0\nG,200,1,101,1,0,0,0\n'
                 'G,300,1,102,1,2,0,0\nE,1000,input-send,1,5,0\n')
        r = self.analyze('E,2000,input-arrive,1,5,3\n', guest)
        self.assertEqual((r['seat'], r['seat_source']), (3, 'initial'))
        self.assertEqual(r['send_arrive']['median'], 1)
        r = self.analyze('E,4000,input-arrive,1,5,2\n', 'E,50,local-seat,2,0,0\n'+guest)
        self.assertEqual((r['seat'], r['seat_source']), (2, 'explicit'))
        self.assertEqual(r['send_arrive']['median'], 3)

    def test_ambiguous_owner_keeps_independent_effect_analysis(self):
        guest = ('E,100,local-seat,1,0,0\nE,200,local-seat,3,0,0\n'
                 'E,1000,input-send,1,5,0\nX,G,1000,1,0,7,12,0,1,1,1\n')
        r = self.analyze('E,2000,input-arrive,1,5,3\n', guest)
        self.assertIsNone(r['seat'])
        self.assertEqual(r['send_arrive'], {})
        self.assertEqual(r['never_drawn'], 1)

    def test_debris_after_last_selection_is_not_credited_as_drawn(self):
        first = 'X,P,4000,1,4,1,1,0,1,1,1\n'
        last = 'X,G,5000,1,4,2,2,0,1,1,1\nW,1,4,2,2,91,8\n'
        r = self.analyze('', first+last)
        self.assertEqual((r['unseen_events'], r['unseen_after_last_selection']), (1, 1))
        self.assertEqual(self.analyze('', last)['unseen_after_last_selection'], 0)
        prior = 'X,G,3000,1,4,1,1,0,1,1,1\nW,1,4,1,1,91,8\n'
        self.assertEqual(self.analyze('', prior+first+last)['unseen_after_last_selection'], 0)

    def test_unseen_burst_at_end_still_in_gross_total(self):
        data = ('X,G,5000,1,4,1,1,0,1,1,1\nW,1,4,1,1,91,3\n'
                'X,G,5010,1,4,2,2,0,1,1,1\nW,1,4,2,2,92,3\n'
                'C,G,5100,1,4,0,0,100,100,1,0\n')
        r = self.analyze('', data)
        self.assertEqual((r['unseen_short_other'], r['unseen_short_at_end']), (2, 2))
        r = self.analyze('', data + 'C,G,51000,1,4,0,0,100,100,1,0\n')
        self.assertEqual((r['unseen_short_other'], r['unseen_short_at_end']), (2, 0))

    def test_trace_end(self):
        r = self.analyze('', 'X,G,5000,1,4,1,1,0,1,1,1\n'
                             'C,G,5100,1,4,0,0,100,100,1,0\n')
        self.assertEqual(r['undrawn_trace_end'], 1)
        self.assertEqual(r['undrawn_unknown'], 0)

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
