"""Deterministic replay, test isolation and evidence gates for the local endurance tool."""
import csv
import itertools
from pathlib import Path
import tempfile
import unittest

from tools import endurance as e
from tools.replay_matrix import extract


class EnduranceTests(unittest.TestCase):
    def test_incomplete_boot_before_telemetry(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root/'online_p1.log').write_text('Online disabled: incomplete game scripts at startup.')
            r = e.inspect(root, dict(exit=1, scenario='crowd', players=2, seconds=180))
            self.assertIn('incomplete_boot', r['issues'])
            self.assertIn('missing_log', r['issues'])
            self.assertIn('harness', r['issues'])

    def test_fault_before_telemetry(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root/'online_p1.log').write_text('test: native access fault')
            r = e.inspect(root, dict(exit=1, scenario='crowd', players=2, seconds=180, script_errors={'1':'overlap'}))
            self.assertTrue({'script_error','missing_log','native_fault'} <= set(r['issues']))

    def test_blocked_join(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root/'online_p1.log').write_text('test: admission timeout, start cancelled')
            r = e.inspect(root, dict(exit=1, scenario='crowd', players=2, seconds=180))
            self.assertIn('admission_timeout', r['issues'])
        for n in (2, 4):
            _, env = e.environment('crowd', n, 4, False, 60, 1, 'unused')
            self.assertIn(f'1:DRTC_TEST_EXPECT_PLAYERS={n}',env.split(';'))

    def test_first_native_error_survives_early_stop(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            self.assertIsNone(e.first_script_error(root))
            log = root/'dr2c_log_test.txt'
            log.write_text('ERROR: not found at " nip " in "weapondef/Sycamore_workbench.df"\n'
                           'ERROR: not found at " dr-title-news "')
            self.assertEqual(e.first_script_error(root), 'workbench-nip')
            record = dict(scenario='doors', profile=3, players=4, asymmetric=False,
                          cap_interval=True, issues=['script_error'], seats=[],
                          script_errors={'1':'workbench-nip'})
            e.report(root, [record], 0, 180, 'Stopped on a critical finding', '', 'sample')
            body = (root/'status.txt').read_text()
            self.assertIn('0 completed of 1 attempts', body)
            self.assertIn('workbench-nip', body)
            log.write_text('ERROR: not found at " .overlap_id@ "')
            self.assertEqual(e.first_script_error(root), 'overlap')

    def test_car_boot_does_not_relabel_missing_host(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root/'dr2c_log_a.txt').write_text('ERROR: not found at " drop " in INTERPRET on line 1, stack: [ "charmisc.df" ]')
            self.assertEqual(e.first_script_error(root), 'charmisc-drop')
            r = e.inspect(root, dict(exit=1,scenario='car',players=4,seconds=180))
            self.assertEqual(len(r['seats']), 4)
            self.assertTrue(r['seats'][0]['missing'])

    def test_text_report(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            copy = root/'copy.txt'
            copy.write_text('# Local game endurance')
            e.report(root, [], 0, 180, 'Running', '', 'sample', copy)
            self.assertEqual(copy.read_bytes(), (root/'status.md').read_bytes())
            copy.write_text('different file')
            e.report(root, [], 0, 180, 'Running', '', 'sample', copy)
            self.assertEqual(copy.read_text(), 'different file')
            self.assertEqual((root/'status.md').read_bytes(), (root/'status.txt').read_bytes())

    def test_grid(self):
        first = list(itertools.islice(e.schedule(123), 56))
        self.assertEqual(first, list(itertools.islice(e.schedule(123), 56)))
        self.assertEqual(len({case[1:5] for case in first}), 56)
        self.assertEqual({case[0] for case in first}, set(e.SCENARIOS))

    def test_motion_fit(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            for n, side, delay in [(1, 'H', 0), (2, 'G', 120000)]:
                (root/f'anim_log_p{n}.csv').write_text(''.join(
                    f'J,{side},{i*16667+delay},1,1,42,3,{i},8,1,0\n' for i in range(30)))
            row, = e.moving_props(root, 2)
            self.assertEqual(row['matched'], 29)
            self.assertEqual(row['p95_px'], 0)
            self.assertLessEqual(abs(row['fitted_ms']-120), 10)

    def test_readiness_window(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root/'anim_log_p1.csv').write_text(
                'E,100,ranged-ready,1,4,0\nE,900000,ranged-ready,0,0,0\n'
                'E,2000000,ranged-ready,1,4,0\n')
            guest = root/'anim_log_p2.csv'
            guest.write_text('E,300000,own_swing,1,23,0\nE,1450000,press-state,2,23,1\n'
                             'E,2500000,own_swing,1,23,0\n')
            issues = []
            e.check_readiness(root, {}, issues)
            self.assertFalse(issues)
            with guest.open('a') as out:
                out.write('E,1500000,own_swing,1,23,0\n')
            e.check_readiness(root, {}, issues)
            self.assertIn('check_readiness', issues)

    def test_held_departure_requires_host_command_and_subsequent_road(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            for n in (1,2):
                (root/f'anim_log_p{n}.csv').write_bytes(b'side\nH,1\n')
            (root/'online_p1.log').write_text('P2 car menu: car-start\n')
            guest = root/'online_p2.log'
            guest.write_text('Joined the party\ntest: guest road rain drawing\ntest: guest view room -1 -> 0\n')
            (root/'resources.csv').write_text('seat,second,private_bytes\n1,70,500\n2,70,500\n')
            def check():
                return e.inspect(root, dict(scenario='car', exit=0, seconds=70, players=2))['issues']
            self.assertEqual(check(), ['return_to_road_unverified'])
            with guest.open('a') as f:
                f.write('test: guest road rain drawing\ntest: panel modal 1\n')
            self.assertEqual(check(), [])

    def test_profiles(self):
        for profile, (rtt, loss, jitter) in enumerate(e.PROFILES):
            _, env = e.environment('reversals', 4, profile, True, 30, 1, Path('fake.txt'))
            for n in range(1, 5):
                prefix = f'{n}:DRTC_'
                delay = rtt//4 if n == 1 else rtt-rtt//4
                for entry in (f'FAKE_LAG_MS={delay}', f'FAKE_JITTER_MS={jitter}',
                              f'FAKE_LOSS_PCT={loss}', 'TEST_CLIPBOARD_FILE=fake.txt'):
                    self.assertIn(prefix+entry, env.split(';'))
            self.assertIn('2:DRTC_TEST_RAPID_RETURN=1', env)
            self.assertIn('1:DRTC_TEST_RENDER_30=1', env)

    def test_sandbox_required(self):
        with self.assertRaises(ValueError):
            e.safe_root(e.REPO)
        with tempfile.TemporaryDirectory() as folder:
            with self.assertRaises(ValueError):
                e.safe_root(Path(folder)/'sandbox')

    def test_playback_limits(self):
        stats = dict(drawn_receive_draw=dict(p95=35), reconcile_px=dict(p95=2),
                     unseen_short_at_end=1, unseen_short_other=2)
        pose = dict(samples=100, exact_before=92, exact_after=95, before=99, after=100)
        self.assertEqual(e.playback_flags(stats, pose, 1),
                         {'slow_playback','movement_review','short_effect_review','pose_review'})
        stats.update(drawn_receive_draw=dict(p95=34.9), unseen_short_other=1)
        self.assertFalse(e.playback_flags(stats, dict(pose, exact_after=96), 6))
        self.assertFalse(e.playback_flags({}, {}, 6))

    def test_evidence(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            def check(kind):
                return e.inspect(root, dict(scenario=kind, exit=0, seconds=75, players=2))['issues']
            self.assertIn('missing_log', check('trip'))
            for n in [1, 2]:
                (root/f'online_p{n}.log').write_text('Joined the party\n')
                (root/f'anim_log_p{n}.csv').write_bytes(b'side\nH,1\n')
            self.assertIn('no_exit_vote_and_summary', check('trip'))
            self.assertIn('no_crossing', check('reversals'))
            self.assertIn('dialogue_incomplete', check('trader'))
            self.assertIn('no_recovery', check('recovery'))
            self.assertIn('no_shot_damage', check('combat'))
            self.assertIn('no_resources', check('car'))
            (root/'resources.csv').write_text('seat,second,private_bytes\n1,75,1000\n')
            self.assertIn('early_exit', check('car'))
            with (root/'anim_log_p1.csv').open('ab') as f:
                f.write(b'D,100,1,1,1,2,0,23,1,12,1,1,2,1,1\n'*2)
            self.assertIn('duplicate_damage', check('combat'))

    def test_host_track_does_not_cross_gaps_or_recycled_ids(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder)/'trace.csv'
            with path.open('w', newline='') as f:
                writer = csv.writer(f)
                for tick in range(500):
                    if tick == 200:
                        continue
                    row = ['0']*43
                    row[0],row[2],row[4],row[26],row[42] = 'H',tick,2,5,int(tick >= 400)
                    writer.writerow(row)
            with self.assertRaises(ValueError):
                extract(path)
            with path.open('a', newline='') as f:
                writer = csv.writer(f)
                for tick in range(500, 640):
                    row[2] = tick
                    writer.writerow(row)
            self.assertEqual(extract(path), b'0,0,5\n'*240)


if __name__ == '__main__':
    unittest.main()
