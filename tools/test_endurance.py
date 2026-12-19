"""Deterministic replay, test isolation and evidence gates for the local endurance tool."""
import csv
import itertools
from pathlib import Path
import tempfile
import unittest

from tools import endurance as e
from tools.pilot import case_config
from tools.replay_matrix import extract


class EnduranceTests(unittest.TestCase):
    def test_network_controls(self):
        with self.assertRaisesRegex(ValueError, 'Simulator lacks'):
            e.verify_network_controls(b'DRTC_FAKE_STEAM')
        e.verify_network_controls(b'DRTC_FAKE_LAG_MS DRTC_FAKE_JITTER_MS DRTC_FAKE_LOSS_PCT')

    def test_two_stop_comparison_checks_epoch_and_equipment(self):
        pre = '1 test: stop state 1 1 3 0 0 100 0 0 0 0 31 0 0 27 0 0\n'
        cut = '2 test: panel modal 1 title "MISSION SUMMARY"\n'
        role = '3 test: stop view 2 0 1\n'
        post = '4 test: stop state 2 1 1 0 8 100 0 0 0 0 31 0 0 0 0 0\n'
        host = pre + cut + post
        guest = pre + cut + role + post
        check = lambda text: e.stop_transition_proof(host, text)
        self.assertEqual(check(guest), dict(observed=True, host_only=True, supplies_match=True,
            slots_match=True, p2_had_equipment=True, p2_slots_clear=True, p2_spectating=True))
        self.assertFalse(check(guest.replace('8 100', '8 99'))['supplies_match'])
        self.assertFalse(check(guest.replace(role, ''))['p2_spectating'])
        self.assertFalse(check(guest.replace(role, '3 test: stop view 2 1 0\n' + role))['p2_spectating'])
        empty = post.replace('state 2 1 1', 'state 2 1 0')
        later = pre + cut + empty + post.replace('state 2', 'state 3')
        self.assertFalse(e.stop_transition_proof(later, later)['observed'])
        changed = check(guest[:-6]+'27 0 0\n')
        self.assertFalse(changed['slots_match'])
        self.assertFalse(changed['p2_slots_clear'])
        for bad in ('', pre+post, guest.replace('state 2', 'state 1'), guest.replace('state 2', 'state 3'),
                    guest.replace(' 8 ', ' 999999 '), guest.replace(' 8 ', ' abc ')):
            self.assertFalse(check(bad)['observed'])

    def test_first_trace_context_is_bounded_and_redacted(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            path = root/'dr2c_log_sample.txt'
            self.assertIsNone(e.script_context(root))
            for word, kind in [('$get', 'local_read'), ('$set', 'local_write')]:
                path.write_text('ERROR: not found at " private " in INTERPRET on line 1, stack: [ secret ]\n'
                                'CALL TRACE:\n  <0>: INTERPRET\n  <1>: '+word+'\n  <2>: evaluate\n'
                                'ERROR: later on line 200\n  <3>: private\n')
                self.assertEqual(e.script_context(root), dict(line=1, context=kind, trace_depth=3))
            path.write_text('ERROR: failure on line 1\n  <0>: evaluate\n  <1>: $get\n')
            self.assertEqual(e.script_context(root)['context'], 'evaluation')
            path.write_text('ERROR: failure on line 270\nCALL TRACE:\n  <0>: $loadfile\n'
                            'ERROR: later\n  <1>: evaluate\n  <2>: $get\n')
            self.assertEqual(e.script_context(root), dict(line=270, context='file_load', trace_depth=1))
            path.write_text('RISKY CODE private\n'+'  <0>: private\n'*50)
            self.assertEqual(e.script_context(root), dict(line=None, context='unknown', trace_depth=32))

    def test_script_failure_inventory_retains_both_versions(self):
        import shutil
        import subprocess
        shell = shutil.which('pwsh') or shutil.which('powershell')
        if not shell:
            self.skipTest('PowerShell unavailable')
        launcher = Path(__file__).resolve().parents[1]/'tests/two_copies.ps1'
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            game = root/'profile_1/game/deathforth'
            game.mkdir(parents=True)
            (game/'locals.df').write_text('first')
            (root/'profile_1/private.log').write_text('raw trace')
            probe = root/'fixture.ps1'
            probe.write_text(r"""
param($Root,$Launcher)
$ErrorActionPreference='Stop'
$Players=1
$RunMarker='probe'
$ast=[Management.Automation.Language.Parser]::ParseFile($Launcher,[ref]$null,[ref]$null)
foreach ($item in $ast.FindAll({param($x) $x -is [Management.Automation.Language.FunctionDefinitionAst]},$true)){
    if ($item.Name -in 'Get-SeatFileDigest','Write-SeatInventory','Save-SeatFailure') {
        . ([scriptblock]::Create($item.Extent.Text))
    }
}
Write-SeatInventory 'start'
Set-Content -LiteralPath (Join-Path $Root 'profile_1/game/deathforth/locals.df') -Value 'second'
Save-SeatFailure 'probe'
Save-SeatFailure 'duplicate'
""")
            cmd=[shell, '-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-File']
            result=subprocess.run(cmd+[str(probe),str(root),str(launcher)],capture_output=True,timeout=20)
            self.assertEqual(result.returncode,0,result.stderr)
            hashes=[]
            for phase in ('start','failure'):
                with (root/f'seat-{phase}-probe.csv').open(encoding='utf-8-sig') as stream:
                    row,=csv.DictReader(stream)
                    self.assertNotIn(str(root),row['file'])
                    self.assertNotEqual(row['sha256'],'unreadable')
                    hashes.append(row['sha256'])
            self.assertNotEqual(*hashes)
            self.assertTrue((root/'preserve-failure.txt').read_text().startswith('probe '))
            index=(root/'failure-files.csv').read_text(encoding='utf-8-sig')
            self.assertIn('private.log',index)
            self.assertNotIn('raw trace',index)
            result=subprocess.run(cmd+[str(launcher),'-Root',str(root)],capture_output=True,timeout=15)
            self.assertIn(b'Preserved failure marker',result.stderr)
            self.assertEqual((root/'profile_1/private.log').read_text(),'raw trace')

    def test_isolated_launcher_stops_on_native_errors_before_game_preparation(self):
        import shutil
        import subprocess
        shell = shutil.which('pwsh') or shutil.which('powershell')
        if not shell:
            self.skipTest('PowerShell unavailable')
        launcher = Path(__file__).resolve().parents[1]/'tests/two_copies.ps1'
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            profile = root/'profile_1/.madgarden/DR2C'
            profile.mkdir(parents=True)
            native = profile/'dr2c_log_test.txt'
            for marker in ('ERROR: compile only', 'ERROR: INVALID TYPE', 'RISKY CODE', 'ERROR: not found at'):
                native.write_bytes(b'\xf3'+marker.encode('ascii')+b' private\n')
                result = subprocess.run([shell, '-NoProfile', '-NonInteractive', '-ExecutionPolicy',
                                         'Bypass', '-File', str(launcher), '-Root', str(root), '-IsolateSeats'],
                                        capture_output=True, timeout=15)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(b'failure marker', result.stderr)
                self.assertNotIn(b'private', result.stdout+result.stderr)
                self.assertTrue(native.exists())

    def test_press_expiry_context_is_bounded_to_the_same_body(self):
        samples = [(100, 1, 20), (200, 1, 16), (300, 2, 20), (400, 1, 4)]
        self.assertEqual(e.expiry_context(samples, 1, [99, 208, 300, 406, 50000]),
                         dict(blocked=1, clear=1, unknown=3))

    def test_vote_interval_requires_one_uninterrupted_ballot(self):
        trace = ('10 test: panel modal 1 title x prompt 7 displayed 1\n'
                 '125 test: panel modal 1 title x prompt 0 displayed 0\n')
        self.assertEqual(e.ballot_window(trace, 20, 100), (7, 10, 125))
        self.assertIsNone(e.ballot_window(trace, 20, 130))
        self.assertIsNone(e.ballot_window(trace.replace('prompt 0', 'prompt 8'), 20, 100))
        self.assertIsNone(e.ballot_window(trace.replace('displayed 1', 'displayed 0'), 20, 100))
        host = trace.replace('prompt', 'ballot').replace('125 test: panel modal 1', '125 test: panel modal 0')
        self.assertEqual(e.ballot_window(host, 20, 100, True), (7, 10, 125))

    def test_retained_ballot_does_not_imply_world_recovery(self):
        trace = ('10 test: panel modal 1 title "V" prompt 2 displayed 1\n'
                 '30 test: retained ballot on reconnect\n'
                 '210 test: vote 2 clicked 0 at 110 ms (1)\n'
                 '240 test: panel modal 1 title "V" prompt 0 displayed 0\n'
                 '262 test: recovery scene matched\n')
        measure = lambda text: e.retained_ballot_timing(text, 20, 35, 200)
        self.assertEqual(measure(trace), dict(ballot=2, closed_after_resume_ms=40,
                                             scene_after_close_ms=22, guest_clicks=1))
        self.assertIsNone(measure(trace.replace('240 test:', '135 test:')))
        self.assertIsNone(measure(trace.replace('prompt 0', 'prompt 3')))
        self.assertIsNone(measure(trace.replace('262 test:', '205 test:')))
        self.assertIsNone(measure(trace+trace))
        self.assertIsNone(measure(trace+'280 test: recovery scene differed\n'))
        self.assertEqual(measure(trace.replace('vote 2', 'vote 3'))['guest_clicks'], 0)
        self.assertIn('no_recovery', e.recovery_issues(dict(verified=False, seats=[
            dict(retained_ballot=measure(trace))])))

    def test_setup_word_errors_are_distinct_from_stock_lookup_errors(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            log = root/'dr2c_log_test.txt'
            log.write_text('ERROR: compile only at " if " in if\nERROR: not found at " later "')
            self.assertEqual(e.first_script_error(root), 'compile_only')
            log.write_text('ERROR: not found at " drqa-check " in INTERPRET')
            self.assertEqual(e.first_script_error(root), 'qa_word_missing')

    def test_recovery_control_does_not_hide_missing_presses_or_camera_steps(self):
        camera = dict(hold=dict(covered=True, peak_px=3.3), resume=dict(covered=True, peak_px=1))
        seat = dict(control_restored=True, verified=False, camera=camera)
        proof = dict(verified=False, restored=True, seats=[seat])
        self.assertEqual(e.recovery_issues(proof), ['recovery_camera_review', 'recovery_press_review'])
        seat['duplicate'] = 1
        self.assertIn('recovery_input_mismatch', e.recovery_issues(proof))
        seat['duplicate'] = 0
        seat['orphan'] = 1
        self.assertIn('recovery_input_mismatch', e.recovery_issues(proof))
        seat.update(orphan=0, verified=True)
        camera['hold']['peak_px'] = 1
        self.assertEqual(e.recovery_issues(proof), [])
        del camera['hold']
        self.assertEqual(e.recovery_issues(proof), ['recovery_camera_incomplete'])
        self.assertEqual(e.recovery_issues(dict(verified=False)), ['no_recovery'])

    def test_baseline_avoids_exit_and_flags_repeated_votes(self):
        flag = '2:DRTC_TEST_BASELINE_WALK=1'
        for kind, players, profile, seed, expected in [
                ('crowd', 2, 0, 77502, True), ('crowd', 4, 0, 77502, False),
                ('doors', 2, 0, 77502, False), ('crowd', 2, 0, 1, False)]:
            _, env = e.environment(kind, players, profile, False, 60, seed, 'unused')
            self.assertEqual(flag in env.split(';'), expected)
        log = ''.join(f'{stamp} test: panel modal {state} title "LEAVING"\n'
                      for stamp, state in [(10, 1), (20, 1), (200, 0), (220, 0), (270, 1)])
        self.assertEqual(e.leave_prompts(log), dict(count=2, completed_ms=190, still_open=True))
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            (folder/'online_p1.log').write_text(log)
            result = e.inspect(folder, dict(case='A2', scenario='crowd', exit=0, players=2, seconds=120))
            self.assertIn('baseline_interrupted', result['issues'])


    def test_draw_review_keeps_missing_references_and_excludes_fallback(self):
        data = dict(pose_fit=dict(still=dict(lost=5, lost_exact_pose=3),
                                  moving=dict(lost=2, lost_mismatch=1, lost_unverified=1),
                                  fallback=dict(lost=5, lost_exact_pose=3)),
                    pose=dict(draw_mismatch=4, matches_previous_tick=3))
        lines = e.draw_review(data)
        self.assertIn("lost 7 matches", lines[0])
        self.assertIn("3 matched", lines[0])
        self.assertIn("1 differed and 3 lacked a classification", lines[0])
        self.assertIn("3 matched the preceding tick", lines[1])
        self.assertEqual(e.draw_review({}), [])

    def test_send_clock_needs_runtime_marker_and_matching_binary_per_seat(self):
        with tempfile.TemporaryDirectory() as folder:
            game = Path(folder)
            dll = game/'steam_api.dll'
            dll.write_bytes(b'diagnostic')
            expected = e.digest(dll)
            self.assertFalse(e.verified_send_clock(game, 1, expected))
            (game/'fake_steam_1.log').write_text('simulation clock: send-us')
            self.assertTrue(e.verified_send_clock(game, 1, expected))
            self.assertFalse(e.verified_send_clock(game, 2, expected))
            dll.write_bytes(b'different')
            self.assertFalse(e.verified_send_clock(game, 1, expected))
            result = e.inspect(game, dict(exit=0, scenario='trader', players=2,
                                          seconds=47, unverified_clocks=[1]))
            self.assertIn('unverified_clock', result['issues'])

    def test_doors_start_indoors_with_native_locks(self):
        actions, env = e.environment('doors', 4, 1, False, 30, 123, 'fake')
        self.assertIn('events/inner/region/easyopen1.df', actions)
        self.assertNotIn('dr-qa-open', actions + env)
        self.assertIn('2:DRTC_TEST_GUEST_DOOR=1', env)
        self.assertIn('3:DRTC_TEST_GUEST_DOOR=1', env)
        self.assertNotIn('easyopen1', e.environment('combat', 4, 1, False, 30, 123, 'fake')[0])

    def test_open_doors_is_opt_in(self):
        actions, env = e.environment('reversals', 2, 1, False, 60, 77505, 'fake')
        self.assertNotIn('dr-qa-open', actions + env)
        setup, lab = e.open_door_fixture(actions, env)
        self.assertIn('TILE_LINK_DOOR = if 0 swap .set-state', setup)
        self.assertIn('1:DRTC_TEST_GUEST_DROPS=', lab)
        self.assertIn('2:DRTC_TEST_CLIPBOARD_FILE=fake', lab)
        with self.assertRaises(ValueError):
            e.open_door_fixture(setup, lab)
        with self.assertRaises(ValueError):
            e.launch(None, None, 'combat', 2, 1, False, 60, 7, 80, door_fixture=True)

    def test_fixture_requires_verified_return(self):
        setup = "100 test: dropped for P2: map{ 0 0 w 1- h 1- ' dr-qa-open boxcall }\n"
        host = '180 test: host P2 room 1 -> 2 at 180\n440 test: host P2 room 2 -> 1 at 440\n'
        first = ('150 test: door walk target 72,24 facing 0 enterable 1 from 75,40 room 1 sites 2\n'
                 '220 test: door prediction confirmed 1 -> 2 input 21 after 70 ms\n')
        back = ('390 test: door walk target 56,296 facing 2 enterable 1 from 56,290 room 2 sites 2\n'
                '470 test: door prediction confirmed 2 -> 1 input 32 after 80 ms\n')
        self.assertTrue(e.door_fixture_coverage(setup+host, first+back))
        self.assertFalse(e.door_fixture_coverage(host, first+back))
        self.assertFalse(e.door_fixture_coverage(setup+host, first))
        self.assertFalse(e.door_fixture_coverage(setup+host, first+back.replace('enterable 1','enterable 0')))
        self.assertFalse(e.door_fixture_coverage(setup+host.replace('2 -> 1','2 -> 3'), first+back))
        self.assertFalse(e.door_fixture_coverage(setup+host, first+back.replace('390 test','450 test')))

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
            self.assertNotIn('no_resources', r['issues'])
            self.assertNotIn('no_cues', r['issues'])
        for n in (2, 4):
            _, env = e.environment('crowd', n, 4, False, 60, 1, 'unused')
            self.assertIn(f'1:DRTC_TEST_EXPECT_PLAYERS={n}',env.split(';'))
            self.assertIn(f'{n}:DRTC_TEST_PRESS_ONLY=1',env.split(';'))

    def test_collection_marks_without_online_log(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            self.assertEqual(e.collection_history(root), dict(rows=0, first_empty=None))
            addon = root/'dr-rare-unlocks.log'
            addon.write_text("unrelated detail\nCollection ready: 0 rare characters, 32 perks, 33 traits\n"
                             "Collection ready: 0 rare characters, 0 perks, 1 traits\n")
            self.assertEqual(e.collection_history(root), dict(rows=2, first_empty=None))
            addon.write_text("Collection ready: 0 rare characters, 32 perks, 33 traits\n"
                             "Collection ready: 0 rare characters, 0 perks, 0 traits\n"*2)
            info = e.collection_history(root)
            self.assertEqual(info, dict(rows=4, first_empty=2))
            row = e.inspect(root, dict(exit=1, scenario='crowd', players=2, profile=1,
                                       seconds=60, asymmetric=False, cap_interval=False,
                                       collections={'1': info}))
            self.assertIn('empty_collection', row['issues'])
            self.assertIn('missing_log', row['issues'])
            self.assertNotIn('script_error', row['issues'])
            self.assertNotIn('script_phases', row)
            e.report(root, [row], 0, 60, 'Stopped on a critical finding', '', 'sample')
            self.assertIn('seat 1 showed zero perks and traits at addon observation 2',
                          (root/'status.txt').read_text())

    def test_native_fault_without_process_exit_is_redacted(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            log = root/'dr2c_log_test.txt'
            log.write_bytes(b'\xf3ERROR: INVALID TYPE (got thing, want tile)\nERROR: not found at private')
            self.assertEqual(e.first_script_error(root), 'invalid_type')
            log.write_text('RISKY CODE details')
            self.assertEqual(e.first_script_error(root), 'risky_code')
            log.write_text('ERROR: unexpected exception with private details')
            self.assertEqual(e.first_script_error(root), 'native_error')
            log.write_text('ERROR: not found at private\nERROR: INVALID TYPE')
            self.assertEqual(e.first_script_error(root), 'missing_word')

    def test_comment_lookup_is_distinct_from_nested_compilation(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            log = root/'dr2c_log_test.txt'
            log.write_text('ERROR: not found at " // " in INTERPRET on line 1116, stack: '
                           '[ "road.df" "events/trade/trader-camp-shared.df" ]\n'
                           'CALL TRACE:\n  <RUN>: //\n  <token>: $loadfile\n')
            self.assertEqual(e.first_script_error(root), 'trader-comment')
            self.assertEqual(e.script_context(root), dict(line=1116, context='file_load', trace_depth=2))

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

    def test_reload_guard_retains_first_failure(self):
        reload = 'Online disabled: incomplete game scripts during reload.'
        startup = 'Online disabled: incomplete game scripts at startup.'
        self.assertEqual(e.script_phase(startup+'\n'+reload), 'startup')
        self.assertEqual(e.script_phase('Steam ready'), 'unknown')
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root/'dr2c_log_host.txt').write_text(
                'ERROR: not found at " lt " on line 270 "weapondef/Sycamore_workbench.df"\n'
                'ERROR: not found at " dr-title-news "')
            (root/'online_p1.log').write_text('Steam ready\ntest: all expected guests ready\n'
                                              +reload+'\n'+startup)
            error = e.first_script_error(root)
            self.assertEqual(error, 'workbench-lt')
            row = e.inspect(root, dict(scenario='prop-probe', profile=1, players=2, seconds=68,
                                       exit=1, asymmetric=False, cap_interval=False,
                                       script_errors={'1':error}))
            self.assertEqual(row['script_phases'], {'1':'reload'})
            self.assertIn('incomplete_boot', row['issues'])
            self.assertIn('script_error', row['issues'])
            e.report(root, [row], 0, 68, 'Stopped on a critical finding', '', 'sample')
            body = (root/'status.txt').read_text()
            self.assertIn('0 completed of 1 attempts', body)
            self.assertIn('script reload failed', body)
            self.assertIn('workbench-lt', body)
            self.assertNotIn('dr-title-news', body)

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

    def test_chair_release_requires_native_read_and_matching_guest_draw(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            host, guest = (root/f'anim_log_p{n}.csv' for n in (1, 2))
            attach = 'E,100,chair-attach,314,7,3\n'
            read = 'E,500,chair-read,314,7,2\n'
            free = 'E,700,chair-detach,314,7,0\n'
            before = 'J,G,200,1,0,314,7,4,5,-7,3\nE,300,chair-press,314,7,2\n'
            after = 'J,G,900,1,0,314,7,4,5,-4,0\n'
            host.write_text(attach+read+free)
            guest.write_text(before+after)
            release, = e.chair_releases(root, 2)
            self.assertTrue(release['verified'])
            self.assertEqual((release['read_ms'], release['release_ms'], release['draw_ms']), (.2, .4, .6))
            for invalid in (attach+free, attach+read+read+free, attach+read+free.replace(',7,0', ',7,315'),
                            attach+read+free.replace('700', '8000000'), attach+read.replace(',7,2', ',7,1')+free):
                host.write_text(invalid)
                self.assertFalse(e.chair_releases(root, 2)[0]['verified'])
            host.write_text(attach+read+free)
            for invalid in ('', after.replace(',314,7', ',314,8'), after.replace('1,0,314', '1,2,314'),
                            after.replace('-4,0', '-4,3')):
                guest.write_text(before+invalid)
                self.assertFalse(e.chair_releases(root, 2)[0]['verified'])

    def test_trader_session_proof_requires_visibility_progress_and_independent_close(self):
        host = ('10 test: npc-safe open seat 0 npc 4 session 5 rev 1 choices 2\n'
                '20 test: npc-safe open seat 1 npc 7 session 8 rev 1 choices 1\n'
                '30 test: npc-sample host=5 guest=8 visible=1 safe=1 vote=0 tick=101\n'
                '40 test: npc-sample host=5 guest=8 visible=1 safe=1 vote=0 tick=102\n'
                '55 test: npc-safe finish seat 1 session 8 rev 1 choice 0\n'
                '60 test: npc-sample host=5 guest=0 visible=1 safe=1 vote=0 tick=103\n'
                '70 test: npc-safe left seat 0 session 5\n'
                '80 test: npc-sample host=0 guest=0 visible=0 safe=1 vote=0 tick=104\n')
        guest = ('25 test: npc-safe guest-show session 8 rev 1 choices 1\n'
                 '50 test: npc-safe auto-pick session 8 rev 1 choice 0\n'
                 '58 test: npc-safe guest-cleared session 8 rev 1\n')
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            def check(h=host, g=guest, observer='', seats=(3, 1, 2)):
                for n, log in enumerate((h, observer, g, ''), 1):
                    (root/f'online_p{n}.log').write_text(log)
                for n, seat in enumerate(seats, 2):
                    (root/f'anim_log_p{n}.csv').write_text(f'E,1,local-seat,{seat},0,0\n')
                return e.trader_dialogue(root, 4)
            proof = check()
            self.assertTrue(proof['verified'])
            self.assertEqual(proof['guest']['process'], 3)
            self.assertEqual(proof['guest']['outcome'], 'finish')
            for outcome in ('left', 'ended'):
                self.assertTrue(check(host.replace('finish', outcome))['verified'])
            for invalid in (host.replace('npc 7', 'npc 4'), host.replace('tick=102', 'tick=101'),
                            host.replace('finish seat 1 session 8', 'finish seat 1 session 88'),
                            host.replace('guest=0 visible=1', 'guest=0 visible=0'),
                            host.replace('vote=0', 'vote=1'), host.replace('left seat 0', 'left seat 1'),
                            host.replace('80 test:', '65 test:')):
                self.assertFalse(check(h=invalid)['verified'])
            for invalid in (guest.replace('session 8', 'session 5'), guest.replace('25 test', '35 test'),
                            guest.replace('guest-cleared', 'lost'), guest.replace('auto-pick', 'lost')):
                self.assertFalse(check(g=invalid)['verified'])
            self.assertFalse(check(observer=guest)['verified'])
            self.assertFalse(check(seats=(1, 2, 3))['verified'])
            self.assertFalse(check(seats=(3, 1, 1))['verified'])
            missing = check(host.replace('safe open seat 0', 'talk no eligible npc found'))
            self.assertFalse(missing['verified'])
            self.assertEqual(missing['missing_target'], 1)
            self.assertEqual(missing['guest']['outcome'], 'finish')

    def test_trader_uses_guest_input_instead_of_scripted_release(self):
        actions, env = e.environment('trader', 4, 2, False, 60, 1, 'fake-clip')
        self.assertLess(actions.index('!npc-talk 0 1'), actions.index('!npc-talk 1 0'))
        self.assertIn('1:DRTC_TEST_OUTDOOR_RAIN=1', env)
        self.assertEqual(env.count('TEST_NPC_CLICK=0:leave:hold'), 4)
        self.assertEqual(env.count('DRTC_TEST_PROP_INPUT=1'), 4)
        self.assertEqual(env.count(e.CHAIR), 2)
        self.assertNotIn('player .drop', env)
        self.assertNotIn('.forcethrow', env)

    def test_trader_observers_must_see_both_releases(self):
        actions = [dict(epoch=1, room=0, object=i, generation=3, verified=True) for i in (41, 42)]
        first, second = [dict(item, release=dict(shown_ms=80), phases=dict(free=dict(matched=4)))
                         for item in actions]
        self.assertTrue(e.observed_releases(actions, [first, second]))
        for altered in (dict(epoch=2), dict(room=1), dict(generation=4), dict(object=43),
                        dict(release=None), dict(phases=dict(free=dict(matched=0)))):
            self.assertFalse(e.observed_releases(actions, [first, dict(second, **altered)]))
        self.assertFalse(e.observed_releases(actions, [first, first]))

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
            self.assertEqual(row['phases']['unknown']['matched'], 29)
            self.assertNotIn('release', row)

    def test_trajectory_phases_share_one_fit_and_require_matching_release(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            host, guest = (root/f'anim_log_p{n}.csv' for n in (1, 2))
            host.write_text(''.join(f'J,H,{20000*i},1,2,42,3,{i},8,1,0,{3 if i<6 else 0}\n'
                                    for i in range(12)))
            def fit(owner, omit=()):
                guest.write_text(''.join(f'J,G,{20000*i+60000},1,2,42,3,{i},8,1,{owner if i<7 else 0}\n'
                                         for i in range(12) if i not in omit))
                row, = e.moving_props(root, 2)
                return row
            row = fit(3)
            self.assertEqual((row['room'], row['object'], row['generation']), (2, 42, 3))
            self.assertEqual(row['phases']['carried']['matched'], 5)
            self.assertEqual(row['phases']['free']['matched'], 6)
            self.assertEqual(row['phases']['free']['different_owner'], 1)
            self.assertEqual(row['release'], dict(host_step_px=1, guest_step_px=1, shown_ms=80))
            self.assertNotIn('release', fit(2))
            self.assertNotIn('release', fit(3, (5, 6)))

    def test_second_empty_period_and_transition_are_visible(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root/'anim_log_p1.csv').write_text(
                'E,100,ranged-ready,1,4,0\nE,900000,ranged-ready,1,0,0\n'
                'E,2000000,ranged-ready,1,4,0\nE,3000000,ranged-ready,1,0,0\n')
            guest = root/'anim_log_p2.csv'
            guest.write_text('E,110,own_swing,1,23,0\nE,920000,press-state,2,23,0\n'
                             'E,920010,own_swing,1,23,0\nE,1400000,press-state,3,23,0\n'
                             'E,2500000,own_swing,1,23,0\nE,3400000,press-state,4,23,0\n'
                             'E,3400010,own_swing,1,23,0\n')
            issues, result = [], {}
            e.check_readiness(root, result, issues)
            self.assertEqual(issues, ['inventory_transition_review', 'check_readiness'])
            stats = result['readiness']
            self.assertEqual([w['presses'] for w in stats['windows']], [0, 2, 0, 1])
            self.assertEqual((stats['dry'], stats['early_empty_predictions']), (1, 1))
            self.assertEqual(stats['after'], 1)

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

            with guest.open('a') as f:
                f.write('test: car menu, 3 items, picking GET OUT\n')
            (root/'online_p1.log').write_text('P2 car menu: car-get-out\n')
            self.assertEqual(check(), ['no_engine_command'])
            (root/'online_p1.log').write_text('test: P1 car menu: car-go\n')
            self.assertEqual(check(), [])
            (root/'online_p1.log').write_text('test: P1 car menu: car-get-out\n')
            self.assertEqual(check(), ['no_engine_command'])
            (root/'online_p1.log').write_text('P2 car menu: car-start\n')
            (root/'online_p3.log').write_text('Joined the party\ntest: guest view room -1 -> 0\n')
            (root/'anim_log_p3.csv').write_bytes(b'side\nG,1\n')
            result = e.inspect(root, dict(scenario='car', exit=0, seconds=70, players=3))
            self.assertIn('return_to_road_unverified', result['issues'])

    def test_car_road_labels_require_every_seat_after_driveout(self):
        intro = '1 test: road label seq=3 hash=12345678 gas=10 portraits=3\n'
        cut = '4 test: ignition 1 -> 2 word 2\n'
        road = '8 test: road label seq=6 hash=0123abcd gas=9 portraits=3\n'
        host = intro+cut+road
        self.assertTrue(e.car_road_proof([host, road, road, road])['verified'])
        voted = host.replace('ignition 1 -> 2 word 2', 'vehicle departing')
        self.assertTrue(e.car_road_proof([voted, road])['verified'])
        for invalid in (intro, '', road.replace('seq=6', 'seq=5'), road.replace('abcd', 'aaaa'),
                        road.replace('gas=9', 'gas=7'), road.replace('portraits=3', 'portraits=1')):
            self.assertFalse(e.car_road_proof([host, road, invalid])['verified'])
        self.assertFalse(e.car_road_proof([intro+road, road])['verified'])

    def test_driveout_recipe_is_repeatable_and_rejects_conflicts(self):
        from build import confirm_car_departure
        recipe = {'patches': {}}
        confirm_car_departure(recipe)
        confirm_car_departure(recipe)
        changes = recipe['patches']['deathforth/car-logic.df']
        self.assertEqual(len(changes), 2)
        self.assertIn('mission{ absentees }', changes[0]['new'])
        self.assertIn("' dr-stay-with-team cyoa-choice-handler!", changes[0]['new'])
        self.assertIn('1 104 dr-party-action drop', changes[0]['new'])
        self.assertIn('0 104 dr-party-action if exit then', changes[0]['new'])
        self.assertIn('dr-check-driveout', changes[1]['new'])
        changes[1]['new'] = 'different handler'
        with self.assertRaises(ValueError):
            confirm_car_departure(recipe)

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
        self.assertEqual(e.playback_flags(dict(action_outcomes={'0': 1}), {}, 1), {'action_review'})
        self.assertEqual(e.playback_flags(dict(actions_pending=1), {}, 1), {'action_review'})
        self.assertEqual(e.playback_flags(dict(actions_interrupted=1), {}, 1), {'action_review'})
        self.assertEqual(e.playback_flags(dict(reconcile_px=dict(n=24,p95=2.09)), {}, 0),
                         {'movement_sample_review'})

    def test_car_departure_keeps_extra_riders_aboard(self):
        for n in (2, 3, 4):
            actions, flags = e.environment('car', n, 6, False, 30, 15, 'unused')
            self.assertIn('restsmall.df', actions)
            self.assertIn('|28000:car-get-out|35000:mission.vehicle@ player .enter', actions)
            self.assertNotIn('GUEST_DROPS=', flags)
            self.assertNotIn('TEST_GUEST_CAR=', flags)
            self.assertEqual(flags.count('TEST_HOLD_CAR='), 1)
            self.assertIn('2:DRTC_TEST_HOLD_DELAY=5500', flags)
            self.assertEqual(flags.count('TEST_ROAD_LABEL='), n)
            self.assertIn('1:DRTC_TEST_SUMMARY_OK=observe', flags)

    def test_combat_seats_and_phases(self):
        _, env = e.environment('combat', 4, 0, False, 60, 1, 'unused')
        for seat in range(2,5):
            self.assertIn(f'{seat}:DRTC_TEST_PRESS_ONLY=1', env)
        self.assertNotIn('DRTC_TEST_PRESS_ONLY', e.environment('car', 4, 0, False, 60, 1, 'unused')[1])
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            host = root/'online_p1.log'
            host.write_text(f'100 test: dropped for P2: {e.ATTACKS[0]}\n'
                            f'200 test: dropped for P2: {e.ATTACKS[1]}\n'
                            '300 test: panel MISSION SUMMARY\n')
            (root/'anim_log_p2.csv').write_text('E,120000,local-cue,1,0,0\nE,210000,local-cue,2,1,0\n')
            trace = root/'anim_log_p1.csv'
            trace.write_text('D,121000,1,1,1,2,0,23,1,12,1,1,2,1,1\n'
                             'D,190000,1,1,1,2,1,23,1,12,1,1,2,1,1\n'
                             'D,220000,1,1,1,3,1,23,1,12,1,1,2,1,1\n'
                             'D,221000,1,1,1,2,1,23,1,12,1,1,2,2,1\n'
                             'D,310000,1,1,1,2,1,23,1,12,1,1,2,1,1\n')
            flags = []
            e.combat_coverage(root, {}, flags)
            self.assertEqual(flags, ['no_shot_damage'])
            trace.write_text('D,121000,1,1,1,2,0,23,1,12,1,1,2,1,1\n'
                             'D,222000,1,1,1,2,1,23,2,12,1,1,2,1,1\n')
            flags = []
            e.combat_coverage(root, {}, flags)
            self.assertEqual(flags, [])

    def test_filtered_shot_setup_keeps_missing_coverage(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root/'online_p1.log').write_text(f'100 test: dropped for P2: {e.ATTACKS[1]}\n'
                                             '900 test: panel MISSION SUMMARY\n')
            (root/'anim_log_p2.csv').write_text('')
            trace = root/'anim_log_p1.csv'
            trace.write_text('E,110000,host-use-filter,0,23,1\n'
                             'E,450000,host-use-filter,0,34,1\n'
                             'E,510000,host-use-filter,4096,23,1\n'
                             'E,950000,host-use-filter,0,23,1\n')
            report, flags = {}, []
            e.combat_coverage(root, report, flags)
            self.assertEqual(report['stocked_p2_presses'], dict(filtered=1, unfiltered=0))
            self.assertIn('only_filtered_shot_presses', flags)
            self.assertIn('no_shot_damage', flags)
            self.assertIn('no_ranged_cue', flags)

    def test_pilot_keeps_exact_profile_and_rejects_ambiguous_cases(self):
        with tempfile.TemporaryDirectory() as folder:
            matrix = Path(folder)/'matrix.csv'
            head = 'case,scenario,players,rtt_ms,loss_pct,jitter_ms_per_way,skew,cap_interval,seed,seconds\n'
            row = 'C2,doors,4,300,5,30,no,yes,479631208,180\n'
            matrix.write_text(head+row)
            self.assertEqual(case_config(matrix, 'C2'), ('doors',4,4,False,30,479631208,180))
            for data in ('', row*2, row.replace('300,','301,'), row.replace('no,','maybe,')):
                matrix.write_text(head+data)
                with self.assertRaises(ValueError):
                    case_config(matrix, 'C2')

    def test_recovery_camera_includes_late_snapshot_and_marks_gaps(self):
        # The first 500 ms can be clean even when the replacement frame jumps.
        rows = [(t, 3, 2, 30. if t<1600000 else 36., 10., 0)
                for t in range(980000, 7020000, 20000)]
        def review(data):
            return e.recovery_camera(data, 3, 2, 1000, 6000)
        metrics = review(rows)
        self.assertTrue(metrics['hold']['covered'] and metrics['resume']['covered'])
        self.assertEqual(metrics['hold']['peak_px'], 6)
        self.assertEqual(metrics['resume']['peak_px'], 0)
        self.assertFalse(review(rows[:30]+rows[33:])['hold']['covered'])
        self.assertFalse(review(rows[:-20])['resume']['covered'])
        self.assertFalse(review([])['hold']['covered'])
        rows[35] = (rows[35][0], 3, 1, 36., 10., 1)
        self.assertFalse(review(rows)['hold']['covered'])

    def test_recovery_requires_same_survivor_clock_and_new_input_on_every_seat(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            clock = '1300 test: resume countdown started\n6300 test: recovery hold ended after 5300 ms\n'
            host_log = '1000 test: disconnecting P2 for reserved-seat recovery\n'+clock
            restored = '1200 test: recovery scene matched frame 17 room 2 actors 9\n'
            host = ''
            for proc, seat in enumerate((3, 1, 2), 2):
                row = f'1,{seat},2,{seat+3},9,77,0,0'
                host += (f'IM,H,990000,{row}\nIM,H,6310000,{row}\n'
                         f'E,6390000,input-arrive,1,1,{seat}\nE,6400000,input-apply,1,1,{seat}\n'
                         f'E,6400000,host-start,{(seat+1)*256+1},14,1\n')
                guest = (f'E,900000,local-seat,{seat},0,0\nIM,G,970000,{row}\nIM,G,6320000,{row}\n'
                         'E,930000,input-send,1,1,1\nE,6340000,press-state,1,42,1\n'
                         'E,6350000,input-send,1,1,1\nE,6460000,input-echo,1,1,5\n')
                (root/f'online_p{proc}.log').write_text((restored if seat == 1 else '')+clock)
                (root/f'anim_log_p{proc}.csv').write_text(guest)
            (root/'online_p1.log').write_text(host_log)
            (root/'anim_log_p1.csv').write_text(host)
            proof = e.recovery_proof(root, 4)
            self.assertTrue(proof['verified'])
            self.assertEqual(proof['seats'][1]['restore_ms'], 200)
            h, g = root/'anim_log_p1.csv', root/'anim_log_p2.csv'
            original = g.read_text()
            g.write_text('E,900000,press-state,29,0,0\n'+original)
            pending = 'E,960000,host-edge,1053,71,13\nE,6320000,host-start,1053,0,0\n'
            h.write_text(pending+host)
            recovered = e.recovery_proof(root, 4)
            self.assertTrue(recovered['verified'])
            self.assertEqual(recovered['seats'][0]['pre_hold_rejections'], 1)
            for invalid in (pending.replace('1053,0,0', '1053,0,1'), pending.replace('960000','500000')):
                h.write_text(invalid+host)
                self.assertFalse(e.recovery_proof(root, 4)['verified'])
            h.write_text(pending+host)
            g.write_text(original)
            self.assertFalse(e.recovery_proof(root, 4)['verified'])
            h.write_text(host.replace('host-start,1025', 'edge-unpolled,1025'))
            lost = e.recovery_proof(root, 4)
            self.assertFalse(lost['verified'])
            self.assertEqual(lost['seats'][0]['unpolled'], 1)
            self.assertEqual(lost['seats'][0]['unpolled_vehicle_context']['other'], 1)
            transitions = ('100 P4 is in the vehicle\n200 P3 left the vehicle\n'
                           '600 P4 left the vehicle\n')
            self.assertEqual(e.vehicle_context(transitions, 3, [0, 300000, 590000, 1000000, 1100001]),
                             dict(riding=1, recently_exited=1, transition=1, other=2))
            h.write_text(host)
            self.assertEqual(proof['seats'][1]['first_apply_ms'], 100)
            for name, old, new in [
                    ('online_p1.log', '6300 test', '6299 test'),
                    ('online_p3.log', 'matched', 'unverified'),
                    ('online_p2.log', 'resume countdown', 'missing'),
                    ('anim_log_p3.csv', '6320000,1,1,2,4,9', '6320000,1,1,2,4,10'),
                    ('anim_log_p2.csv', '6320000,1,3,2', '6320000,1,3,4'),
                    ('anim_log_p4.csv', 'local-seat,2', 'local-seat,3'),
                    ('anim_log_p3.csv', '6350000,input-send', '6350000,missing'),
                    ('anim_log_p2.csv', 'input-echo', 'missing'),
                    ('anim_log_p1.csv', 'input-apply,1,1,3', 'input-apply,1,1,2'),
                    ('anim_log_p1.csv', 'host-start,513', 'host-start,514'),
                    ('anim_log_p1.csv', 'host-start,513', 'host-start,513,14,1\nE,6400010,host-start,513')]:
                path = root/name
                original = path.read_text()
                self.assertIn(old, original)
                path.write_text(original.replace(old, new))
                self.assertFalse(e.recovery_proof(root, 4)['verified'], (name, old))
                path.write_text(original)

    def test_trip_exit_panels(self):
        summary = '3 test: panel modal 1 title "MISSION SUMMARY"\n'
        for title in ('LEAVING', 'The Way Out'):
            prompt = f'1 test: panel modal 1 title "{title}" choices 2\n'
            self.assertTrue(e.trip_exit_observed(prompt + summary))
            for bad in (summary + prompt, prompt, prompt.replace('modal 1', 'modal 0') + summary,
                        prompt + summary.replace('modal 1', 'modal 0'),
                        prompt.replace(title, title + ' tutorial') + summary,
                        'hint: ' + prompt + summary, title + '\n' + summary):
                self.assertFalse(e.trip_exit_observed(bad), bad)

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
            for n in [1, 2]:
                with (root/f'online_p{n}.log').open('a') as log:
                    log.write('1 test: panel modal 1 title "The Way Out"\n'
                              '2 test: panel modal 1 title "MISSION SUMMARY"\n')
                self.assertEqual('no_exit_vote_and_summary' in check('trip'), n == 1)
            self.assertIn('no_crossing', check('reversals'))
            self.assertIn('dialogue_incomplete', check('trader'))
            self.assertIn('no_recovery', check('recovery'))
            self.assertIn('incomplete_shot_setup', check('combat'))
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
