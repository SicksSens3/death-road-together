"""Protocol 77 QA only. Rotate isolated, muted fake-Steam sessions on Windows.
A finished run is not a pass unless the summary and scenario counters agree.
"""
import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import random
import re
import secrets
import shutil
import subprocess
import time

if __package__:
    from .session_monitor import Monitor
else:
    from session_monitor import Monitor

REPO = Path(__file__).resolve().parents[1]
DLL = REPO / 'build/road-bench/Online Mod/overlay/dr_online.dll'
FAKE = REPO / 'target/fake_steam/steam_api.dll'
START = '16000:0 14 dr-party-action drop 0 saveslot! cyoa{ start-the-actual-game-here }'
PROFILES = ((10, 0, 0), (50, 0, 0), (100, 1, 8), (200, 3, 15), (300, 5, 30),
            (450, 10, 35), (50, 5, 225))
SCENARIOS = ('combat', 'doors', 'trader', 'recovery', 'trip', 'car', 'crowd', 'reversals')
CHAIR = 'chair player .pos lt .pos! lt player .carry'
ATTACKS = ('WEAPON_ALUMINUM player .character@ .weapona! 0 player .weapon_slot_using!',
           'WEAPON_PISTOL player .character@ .weapona! 0 player .weapon_slot_using! 99 LOOT_BULLET player .character@ .lootamt!')
TARGET = ' 1 zombs player .pos lt .pos! player .pos.y@ 12 - lt .pos.y!'


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def environment(kind, players, profile, asymmetric, fps, seed, clipboard):
    randomizer = random.Random(seed)
    rtt, loss, jitter = PROFILES[profile]
    actions = START
    env = [f'1:DRTC_TEST_EXPECT_PLAYERS={players}', '1:DRTC_QA_ROAD_AUTOPICK=1', '1:DRTC_QA_ROAD_PICK_MS=2000']
    for n in range(1, players+1):
        prefix = str(n)+':DRTC_'
        lag = rtt//2 if not asymmetric else (rtt//4 if n == 1 else rtt-rtt//4)
        env.extend(prefix+x for x in (f'FAKE_LAG_MS={lag}', f'FAKE_JITTER_MS={jitter}',
                   f'FAKE_LOSS_PCT={loss}', f'TEST_CLIPBOARD_FILE={clipboard}',
                   'TEST_ANIM_LOG=1', 'TEST_NET_LOG=1', 'TEST_INTERACT_LOG=1',
                   'TEST_DOOR_LOG=1', 'TEST_NPC_LOG=1', 'TEST_HIT_LOG=1', 'TEST_WEATHER_LOG=1'))
        if n > 1:
            env += [prefix+'TEST_GUEST_VOTE=0', prefix+('TEST_GUEST_CAR=35' if kind == 'car' else 'TEST_GUEST_CAR=1300')]
            if kind in ('doors', 'reversals') and n < 4:
                env.append(prefix+'TEST_GUEST_DOOR=1')
                if kind == 'reversals':
                    env.append(prefix+'TEST_RAPID_RETURN=1')
            elif kind in ('combat', 'crowd', 'recovery', 'doors', 'reversals'):
                env += [prefix+'TEST_GUEST_WALK='+('still' if kind == 'combat' else str(randomizer.choice((400, 700, 1100)))),
                        prefix+'TEST_GUEST_MELEE=1']
            if kind == 'car':
                env.append(prefix+'TEST_HOLD_CAR=1')
        if kind in ('trip', 'car'):
            env.append(prefix+'TEST_ROAD_RAIN=1')
        if kind == 'trip':
            env.append(prefix+'TEST_WALK_OUT=1')
        if kind == 'trader':
            env += [prefix+'TEST_PROP_PATH=1', prefix+'TEST_NPC_CLICK=0:leave']
    if kind == 'trip':
        # Use an indoor opening with a walkable entrance. Vehicle departures
        # have their own driver. Leave all subsequent road choices natural.
        actions += '|21500:road{ "events/stomach/multistory.df" $load-region to-mission }'
    if kind == 'combat':
        env.append('2:DRTC_TEST_PRESS_ONLY=1')
    if kind in ('combat', 'crowd'):
        words = ATTACKS*4
        if kind == 'combat':
            empty = ATTACKS[1].replace('99 LOOT_BULLET', '0 LOOT_BULLET')
            words = (ATTACKS[0], ATTACKS[1], empty, ATTACKS[1])+words
        env.append('1:DRTC_TEST_GUEST_DROPS='+'|'.join(word+TARGET for word in words))
    if kind == 'car':
        actions += "|21500:road{ dr-visit-trade-camp1 }|25000:car-get-out|29000:mission.vehicle@ player .enter"
        env.append('1:DRTC_TEST_GUEST_DROPS=mission.vehicle@ player .enter')
    if kind == 'readiness':
        # The safe camp lets us test an empty inventory without a combat death
        # cutting off the second half of the comparison.
        actions += "|21500:road{ dr-visit-trade-camp1 }|25000:car-get-out"
        full = ATTACKS[1]
        env.extend(['2:DRTC_TEST_GUEST_WALK=still', '2:DRTC_TEST_PRESS_ONLY=1',
                    '1:DRTC_TEST_GUEST_DROPS='+'|'.join((full, full.replace('99 LOOT_BULLET', '0 LOOT_BULLET'), full))])
    if kind == 'recovery':
        actions += '|48500:!disconnect-p2'
    if kind == 'trader':
        actions += "|21500:road{ dr-visit-trade-camp1 }|25000:car-get-out"
        actions += '|38000:!npc-state|40000:!npc-talk 1 0|42000:!npc-state|45000:!npc-talk 0 1|47500:!npc-state|49000:!npc-leave|52000:!npc-state'
        env.append('1:DRTC_TEST_GUEST_DROPS='+'|'.join((CHAIR, 'player .drop', CHAIR, 'player .forcethrow')))
    if fps == 30:
        env.append('1:DRTC_TEST_RENDER_30=1')
    return actions, ';'.join(env)


def safe_root(root):
    root = root.absolute()
    build = (REPO/'build').resolve()
    if (root.name != 'sandbox' or not root.resolve().is_relative_to(build)
            or root.resolve() != root or root.is_junction() or root.is_symlink() or not (root/'ModdedGame/prog.exe').is_file()
            or (root/'Online Mod/config/game.txt').exists()):
        raise ValueError("Expected an isolated sandbox with a local ModdedGame copy")
    for folder in (root/'Online Mod', root/'ModdedGame', *(root/f'profile_{n}' for n in range(1,5))):
        if folder.is_symlink() or folder.is_junction() or folder.resolve() != folder:
            raise ValueError("Unexpected redirect in test sandbox")
    for item in root.rglob('*'):
        if item.is_symlink() or item.is_junction():
            raise ValueError("Redirected sandbox entry")
    cache = root/'Online Mod/GameCache'
    if cache.resolve() != cache or digest(FAKE) != digest(cache/'steam_api.dll'):
        raise ValueError("The disposable game must already use fake Steam")
    if b'z-body' not in DLL.read_bytes() or b'local-cue' not in DLL.read_bytes():
        raise ValueError("Use the instrumented build")
    return root


def first_script_error(origin):
    # Keep the first interpreter failure, never raw trace strings. The
    # title and recruit errors that follow a failed dictionary are secondary.
    for native in sorted(origin.glob('dr2c_log*.txt')):
        with native.open(errors='ignore') as stream:
            for line in stream:
                if 'ERROR: not found at' not in line:
                    continue
                if '.overlap_id@' in line:
                    return 'overlap'
                if ' nip ' in line and 'Sycamore_workbench.df' in line:
                    return 'workbench-nip'
                if ' drop ' in line and 'charmisc.df' in line:
                    return 'charmisc-drop'
                if 'dr-title-news' in line:
                    return 'title'
                return 'missing_word'
    return None


def launch(root, out, kind, players, profile, asymmetric, fps, seed, seconds):
    root = safe_root(root)
    out.mkdir()
    actions, env = environment(kind, players, profile, asymmetric, fps, seed, root/'fake-clip.txt')
    marker = secrets.token_hex(16)
    cmd = ['powershell.exe', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File',
           str(REPO/'tests/two_copies.ps1'), '-Root', str(root), '-Dll', str(DLL), '-Players', str(players),
           '-Seconds', str(seconds), '-SkipTutorial', '-FailOnCrash', '-MeasureResources', '-Background', '-IsolateSeats', '-RunMarker', marker,
           '-Shots', str(out/'shot'), '-HostEval', actions, '-Env', env]
    proc = subprocess.run(cmd, env=dict(os.environ, SDL_AUDIODRIVER='dummy', DRTC_NO_UPDATE_CHECK='1'),
                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                          creationflags=subprocess.CREATE_NO_WINDOW)
    record = dict(scenario=kind, players=players, profile=profile, asymmetric=asymmetric,
                  cap_interval=fps == 30, seed=seed, seconds=seconds, exit=proc.returncode)
    for n in range(1, players+1):
        origin = root/f'profile_{n}/.madgarden/DR2C'
        # An early launcher failure may leave the previous profile intact.
        token = root/f'profile_{n}/run.id'
        if not token.is_file() or token.read_text(encoding='ascii').strip() != marker:
            record.setdefault('stale_profiles', []).append(n)
            continue
        error = first_script_error(origin)
        if error:
            record.setdefault('script_errors', {})[str(n)] = error
        for name in ('online.log', 'anim_log.csv', 'net_telemetry.csv'):
            path = origin/name
            if path.exists():
                shutil.copyfile(path, out/f'{path.stem}_p{n}{path.suffix}')
    return record


def check_readiness(folder, result, issues):
    with (folder/'anim_log_p1.csv').open() as source:
        changes = [(int(row[1]), int(row[4])) for row in csv.reader(source)
                   if len(row) == 6 and row[2] == 'ranged-ready']
    dry = next((t for t, stock in changes if not stock), None)
    full = next((t for t, stock in changes if dry and t > dry and stock), None)
    if not dry or not full:
        issues.append('missing_inventory_change')
        return
    counters = dict(before=0, dry=0, after=0, empty_presses=0)
    with (folder/'anim_log_p2.csv').open() as source:
        for row in csv.reader(source):
            if len(row) != 6 or row[2] not in ('press-state','own_swing'):
                continue
            time_us = int(row[1])
            if dry+300000 <= time_us < full:
                if row[2] == 'press-state':
                    counters['empty_presses'] += 1
                elif int(row[3]):
                    counters['dry'] += 1
            elif row[2] == 'own_swing' and int(row[3]):
                if time_us < dry:
                    counters['before'] += 1
                elif time_us >= full+300000:
                    counters['after'] += 1
    result['readiness'] = counters
    if counters['dry'] or not all(counters[k] for k in ('before', 'after', 'empty_presses')):
        issues.append('check_readiness')


def inspect(folder, result):
    seats, issues = [], []
    if result.get('stale_profiles'):
        issues.append('stale_profile')
    if result.get('script_errors'):
        issues.append('script_error')
    if result['exit']:
        issues.append('harness')
    for n in range(1, result['players']+1):
        path = folder/f'online_p{n}.log'
        trace = folder/f'anim_log_p{n}.csv'
        log = path.read_text(errors='replace') if path.exists() else ''
        if 'Online disabled: incomplete game scripts' in log:
            issues.append('incomplete_boot')
        if 'admission timeout, start cancelled' in log:
            issues.append('admission_timeout')
        if any(k in log for k in ('DEATH ERROR', 'test: native access fault', 'test: guest fault ')):
            issues.append('native_fault')
        if not path.exists() or not trace.exists():
            # Preserve the seat index even if the host never reached the DLL.
            seats.append({'missing': 1})
            issues.append('missing_log')
            continue
        data = Monitor(folder, f'_p{n}').read()
        counts = {k: v for k, v in data.items() if k.startswith(('door_', 'restored_scenes', 'recovery_mismatches', 'max_hold', 'peak_snap', 'input_echo_p',
                  'reconcile_max', 'recoveries', 'resume_countdowns', 'damage_', 'p2_', 'p3_', 'p4_'))}
        for marker, key in [('MISSION SUMMARY', 'summary_lines'), ('LEAVING', 'leaving_lines'),
                            ('npc-safe open', 'dialogs'), ('npc-safe leave', 'closed'),
                            ('Joined the party', 'joined'), ('test: panel modal 1', 'ballots'),
                            ('test: car menu', 'car_menu'), ('door walk crossing', 'crossings')]:
            counts[key] = log.count(marker)
        if n > 1 and not counts['joined']:
            issues.append('join')
        if any(v for k,v in counts.items() if k.endswith('_duplicate_damage')):
            issues.append('duplicate_damage')
        counts['timeouts'] = log.count('(timeout,')
        counts['refusals'] = log.count('(input_ack,')
        if counts.get('peak_snap_counter',0) or counts.get('door_rollbacks',0):
            issues.append('correction')
        body = trace.read_bytes()
        counts['actors'] = body.count(b'\nH,')+body.count(b'\nG,')
        counts['props'] = body.count(b'\nJ,')
        counts['cues'] = body.count(b',local-cue,')
        counts['frames'] = body.count(b'\nC,')
        counts['ranged_cues'] = len(re.findall(rb',local-cue,\d+,1,', body))
        counts['road_rain'] = log.count('guest road rain drawing')
        # Held input uses the real button path and bypasses the scripted pick log.
        # Verify the host executed the command and rain returned after entry.
        counts['engine_commands'] = len(re.findall(r'P[234] car menu: car-(?:start|go)\b', log))
        tail = log.partition('test: guest view room')[2]
        counts['after_car'] = int('guest road rain drawing' in tail and 'test: panel modal 1' in tail)
        counts['npc_guest'] = log.count('npc-safe guest-show')
        counts['dangerous_dialogue'] = len(re.findall(r'npc-talk seat=\d+ npc=\d+ safe=0',log))
        counts['spectator_changes'] = log.count('(spectator,')
        counts['door_deferred'] = log.count('door preview deferred')
        counts['door_adjustments'] = log.count('door walk realign')
        counts['door_grace'] = log.count('door prediction grace')
        counts['door_starts'] = log.count('door prediction start')
        counts['chair_scripts'] = log.count('dropped for P2: chair')
        counts['throws'] = log.count('dropped for P2: player .forcethrow')
        if counts.get('recovery_mismatches',0):
            issues.append('recovery_mismatch')
        if not counts['actors']:
            issues.append('no_mission')
        seats.append(counts)
    samples = folder/'resources.csv'
    if samples.exists():
        with samples.open(encoding='utf-8-sig') as f:
            values = list(csv.DictReader(f))
        if not values:
            issues.append('no_resources')
        if values:
            result['peak_private_mb'] = round(max(int(x['private_bytes']) for x in values)/1048576, 2)
            if len({x['seat'] for x in values if int(x['second'])==result['seconds']}) != result['players']:
                issues.append('early_exit')
    else:
        issues.append('no_resources')
    if len(seats) == result['players'] and 'missing_log' not in issues:
        kind = result['scenario']
        def any_guest(key):
            return any(s.get(key) for s in seats[1:])
        if kind in ('doors','reversals') and not any_guest('door_confirmations'):
            issues.append('no_crossing')
        if kind == 'trip' and not all(s['summary_lines'] and s['leaving_lines'] for s in seats):
            issues.append('no_exit_vote_and_summary')
        if kind == 'trader':
            if seats[0].get('dangerous_dialogue'):
                issues.append('dangerous_camp')
            if not (seats[0]['dialogs'] and seats[0]['closed'] and any_guest('npc_guest')):
                issues.append('dialogue_incomplete')
            if not (seats[0]['throws'] and seats[0]['chair_scripts'] >= 2 and any_guest('props')):
                issues.append('props_incomplete')
        if kind == 'car':
            if not seats[0]['engine_commands']:
                issues.append('no_car_menu')
            if not any_guest('after_car'):
                issues.append('return_to_road_unverified')
        if kind == 'trip' and not any_guest('road_rain'):
            issues.append('no_guest_rain')
        if kind == 'recovery' and not (seats[0].get('recoveries') and seats[0].get('resume_countdowns')
                and any_guest('restored_scenes') and any_guest('recoveries') and any_guest('resume_countdowns')):
            issues.append('no_recovery')
        if kind in ('combat','crowd') and not any_guest('cues'):
            issues.append('no_cues')
        if kind == 'readiness':
            check_readiness(folder, result, issues)
        if kind == 'combat':
            if not any_guest('ranged_cues'):
                issues.append('no_ranged_cue')
            for action in ('melee', 'shot'):
                if not any(v for k,v in seats[0].items() if k.endswith('_'+action+'_damage')):
                    issues.append('no_'+action+'_damage')
    result.update(seats=seats,issues=sorted(set(issues)))
    return result


def moving_props(folder, guest):
    """Check matching moving furniture by generation, with one common delay per trajectory."""
    import bisect
    import math
    def paths(n):
        objects = {}
        with (folder/f'anim_log_p{n}.csv').open(encoding='ascii') as source:
            for line in source:
                if not line.startswith('J,'):
                    continue
                a = line.strip().split(',')
                if len(a) != 11:
                    continue
                objects.setdefault(tuple(a[3:7]), []).append((int(a[2]), tuple(map(float, a[7:10]))))
        return objects
    host, shown = paths(1), paths(guest)
    results = []
    for key, track in host.items():
        moving = [(t, xyz) for (_, before), (t, xyz) in zip(track, track[1:])
                  if math.dist(before, xyz) > .2]
        if len(moving) < 5:
            continue
        actual = shown.get(key, [])
        record = dict(moving=len(moving), matched=0)
        results.append(record)
        if not actual:
            continue
        times, coords = zip(*actual)
        best = float('inf')
        # Include missing observations in the score to avoid selecting a
        # spurious offset that only explains one endpoint of a throw.
        for delay in range(0, 901, 5):
            errors = []
            for at, xyz in moving:
                t = at+delay*1000
                j = bisect.bisect_left(times, t)
                if j and (j == len(times) or t-times[j-1] <= times[j]-t):
                    j -= 1
                if abs(times[j]-t) <= 35000:
                    errors.append(math.dist(coords[j], xyz))
            score = sum(min(x, 32.) for x in errors)+32.*(len(moving)-len(errors))
            if errors and score < best:
                best = score
                errors.sort()
                record.update(matched=len(errors), fitted_ms=delay,
                              p95_px=round(errors[int(.95*(len(errors)-1))], 2),
                              max_px=round(errors[-1], 2))
    return results


def playback_flags(stats, proof, profile):
    flags = set()
    if proof.get('samples',0) >= 100 and (proof['after'] < proof['before'] or
            proof['exact_after'] < proof['exact_before']):
        flags.add('pose_regression')
    if stats.get('unknown_actions') or stats.get('unmatched'):
        flags.add('unpaired')
    if stats.get('drawn_receive_draw', {}).get('p95', 0) >= 35:
        flags.add('slow_playback')
    if stats.get('reconcile_px',{}).get('p95',0) > (1.5 if profile < 3 else 3):
        flags.add('movement_review')
    if stats.get('eligible_cues',0)>stats.get('presented_cues',0):
        flags.add('cue_review')
    if stats.get('first_cue_ms',{}).get('p95',0)>17:
        flags.add('cue_delay')
    if proof.get('samples', 0) >= 100 and (100*proof['after'] <= 99*proof['samples'] or
            100*proof['exact_after'] <= 95*proof['samples']):
        flags.add('pose_review')
    if stats.get('unseen_short_other', 0) > stats.get('unseen_short_at_end', 0):
        flags.add('short_effect_review')
    return flags


def playback(folder, result):
    """Separate delivery and view delays on this machine's shared clock."""
    if __package__:
        from .latency_trace import paired_attacks, stages
    else:
        from latency_trace import paired_attacks, stages
    if 'missing_log' in result['issues'] or 'no_mission' in result['issues']:
        return result
    flags = set(result['issues'])
    for n, seat in enumerate(result['seats'][1:], 2):
        try:
            stats = stages(folder, n)
            paired = paired_attacks(folder, n)
            if result['scenario'] == 'trader':
                traces = moving_props(folder, n)
                seat['moving_props'] = traces
                if not traces or any(t['matched'] < .8*t['moving'] or t.get('p95_px', 0) > 5 for t in traces):
                    flags.add('check_trajectories')
        except (ValueError, IndexError, KeyError, OSError) as exc:
            seat['analysis_error'] = type(exc).__name__
            flags.add('trace_incomplete')
            continue
        seat['timing'] = {k: stats[k] for k in (
            'draws', 'drawn_sequences', 'drawn_over_200_before_receive', 'drawn_receive_draw',
            'drawn_send_receive', 'unmatched', 'send_echo', 'unknown_actions', 'guest_actions',
            'unseen_short_away', 'unseen_short_other', 'unseen_short_at_end', 'undrawn_unknown', 'rescued_sprites',
            'early_sprites', 'short_events', 'reconcile_px', 'first_cue_ms',
            'action_ack_ms', 'actions_pending', 'actions_opened', 'action_outcomes', 'eligible_cues', 'presented_cues',
            'blend_px_s', 'residual_px', 'buffer_ms', 'scene_age_ms') if k in stats}
        seat['seat_source'] = stats['seat_source']
        if stats['seat'] is None:
            flags.add('input_seat_unknown')
        seat['agreement'] = paired.get('actor', {})
        seat['entry'] = paired.get('actor_entry', {})
        seat['pose'] = paired.get('pose', {})
        flags.update(playback_flags(stats, seat['pose'], result['profile']))
        for group in (seat['agreement'], seat['entry']):
            if group.get('samples',0) >= 100 and group['after'] < group['before']:
                flags.add('attack_regression')
    result['issues'] = sorted(flags)
    return result


def schedule(seed):
    rng = random.Random(seed)
    # Each block covers the entire link / party size / cap / direction grid.
    while True:
        grid = [(p, n, cap, skew) for p in range(len(PROFILES)) for n in (2, 4)
                for cap in (30, 60) for skew in (True, False)]
        rng.shuffle(grid)
        scenarios = list(SCENARIOS)*(len(grid)//len(SCENARIOS))
        rng.shuffle(scenarios)
        for kind, item in zip(scenarios, grid):
            yield kind, *item, rng.randrange(1, 2**31)


def report(out, rows, elapsed, goal, status, attempt, fingerprint, mirror=None):
    flagged = sum(bool(r['issues']) for r in rows)
    completed = len(rows) - int(bool(rows) and status == 'Stopped on a critical finding')
    lines = ['# Local game endurance', '', status, '',
             f'{elapsed} of {goal} planned game seconds credited. {completed} completed of {len(rows)} attempts. '
             f'{flagged} sessions need review. {attempt}', '',
             'Times exclude setup and analysis. Sessions restart from disposable profiles. '
             'Cap intervals switch from normal speed to 30 FPS and back. '
             'Delay is the base round trip before receive jitter. Loss applies to unreliable traffic.',
             '', 'Create an empty file named STOP in the test output folder to finish after the active session.' if status=='Running' else 'No active session in this report.',
             '', 'Instrumented DLL SHA-256 `'+fingerprint+'`', '',
             '| Run | Scenario | Players | RTT ms | Jitter ms per way | Loss % | Skew | Cap | Confirmed | Rollbacks | Damage events | Result |',
             '|---|---|---|---|---|---|---|---|---|---|---|---|']
    for i, r in enumerate(rows, 1):
        delay, loss, jitter = PROFILES[r['profile']]
        def total(key):
            return sum(s.get(key, 0) for s in r['seats'])
        damage = sum(v for s in r['seats'] for k,v in s.items()
                     if k.endswith(('_melee_damage','_shot_damage')))
        outcome = ', '.join(r['issues']) or 'observed'
        if r.get('script_errors'):
            outcome = 'script load failed before play'
            if 'native_fault' in r['issues']:
                outcome += ', native fault'
            # The full list of secondary symptoms stays in sessions.json.
        lines.append(f"| {i} | {r['scenario']} | {r['players']} | {delay} | {jitter} | {loss} | "
                     f"{r['asymmetric']} | {r['cap_interval']} | {total('door_confirmations')} | "
                     f"{total('door_rollbacks')} | {damage} | {outcome} |")
    for index, row in enumerate(rows, 1):
        if row.get('script_errors'):
            lines.append(f"Session {index} was not credited. Check interpreter initialization before diagnosing network or gameplay symptoms.")
        for seat, error in row.get('script_errors', {}).items():
            lines.append(f'Session {index}, seat {seat} failed during script loading ({error}).')
        for seat, data in enumerate(row['seats'], 1):
            if data.get('door_rollbacks'):
                lines.append(f"Session {index}, seat {seat} recorded {data.get('timeouts',0)} door timeouts, "
                             f"{data.get('refusals',0)} refusals and {data.get('spectator_changes',0)} spectator changes.")
            for key in ('agreement', 'entry', 'pose'):
                stats = data.get(key,{})
                if stats.get('samples') and stats['after'] < stats['before']:
                    lines.append(f"Session {index}, seat {seat}, {key} lost {stats['before']-stats['after']} "
                                 f"within-one-tick matches across {stats['samples']} samples.")
    poses = [s['pose'] for r in rows for s in r['seats'] if s.get('pose',{}).get('samples')]
    if poses:
        def score(key):
            return sum(s.get(key,0) for s in poses)
        lines.extend(['', f"Matched host movement ticks in {score('samples')} active attack samples.",
                      f"Exact matches changed from {score('exact_before')} to {score('exact_after')}.",
                      f"Within one tick changed from {score('before')} to {score('after')}.",
                      f"Exact agreement = {100*score('exact_after')/score('samples'):.2f}%. Within one tick = {100*score('after')/score('samples'):.2f}%.",
                      f"Idle host samples showing an attack = {score('idle_after')} of {score('idle')}.",
                      'The attack_regression flag separately compares attacks at position-fitted delays.'])
    timing = [s['timing'] for row in rows for s in row['seats'] if s.get('timing')]
    if timing:
        lines.extend(['', 'Review P95 correction above 1.5 pixels at 10 to 100 ms without severe jitter, '
                      'or 3 pixels in stress profiles. Effect playback target is below 35 ms from receipt.',
                      'Pose targets are above 95% exact and 99% within one tick for at least 100 active samples.',
                      'Short effect reviews exclude samples cut off at trace end and track room changes separately.'])
        for key, label in [('reconcile_px','Position correction (pixels before smoothing)'),
                           ('residual_px','Remaining smoothing offset at render (pixels)'),
                           ('blend_px_s','Estimated correction speed (pixels/s)'),
                           ('first_cue_ms','First local feedback from predicted start (ms)'),
                           ('action_ack_ms','Action response (ms)'),('buffer_ms','Playback buffer (ms)'),
                           ('scene_age_ms','Time since last scene receipt (ms)'),
                           ('drawn_receive_draw','Effect receipt to draw (ms)')]:
            observed = [v[key]['p95'] for v in timing if v.get(key,{}).get('n')]
            if observed:
                lines.append(f'{label}, worst guest-session P95 = {max(observed):.2f}.')
        def count(key):
            return sum(t.get(key, 0) for t in timing)
        if count('actions_opened'):
            def outcome(code):
                return sum(t.get('action_outcomes',{}).get(str(code),0) for t in timing)
            lines.extend(['',f"First cues recorded for {count('presented_cues')} of {count('eligible_cues')} eligible presses.",
                          f"Predicted actions = {count('actions_opened')}. Host accepted {outcome(1)}, declined {outcome(0)}, "
                          f"expired or changed owner {outcome(2)}, unresolved {count('actions_pending')}.",
                          'Host acceptance tracks the action start. Damage is measured separately.'])
        lines.extend(['', f"Of {count('drawn_sequences')} drawn effect updates, "
                      f"{count('drawn_over_200_before_receive')} already exceeded 200 ms at receipt.",
                      f"Short effects unseen around transitions totaled {count('unseen_short_away')}. "
                      f"Other unseen effects totaled {count('unseen_short_other')}, including "
                      f"{count('unseen_short_at_end')} near the end of a recording."])
    text_report = '\n'.join(lines)+'\n'
    for name, text in [('status.md', text_report), ('status.txt', text_report),
                       ('sessions.json', json.dumps(rows, indent=2))]:
        tmp = out/(name+'.tmp')
        tmp.write_text(text, encoding='utf8')
        # A viewer can hold the last report open on Windows. Preserve the
        # replacement alongside it and keep the independent outputs current.
        try:
            tmp.replace(out/name)
        except PermissionError:
            if name == 'sessions.json':
                raise

    # A workspace copy can still be opened if the worktree viewer fails.
    # An open viewer or unavailable destination must not stop the test.
    if mirror is not None:
        try:
            if not mirror.is_symlink() and mirror.is_file():
                with mirror.open('r+', encoding='utf8') as stream:
                    if stream.read(128).startswith('# Local game endurance'):
                        stream.seek(0)
                        stream.write(text_report)
                        stream.truncate()
        except (OSError, UnicodeError):
            pass


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, required=True, help='Prepared Rest Stop sandbox under build/')
    parser.add_argument('--tour', type=Path, required=True, help='Prepared normal location sandbox under build/')
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--seconds', type=int, default=28800)
    parser.add_argument('--seed', type=int, default=7612)
    parser.add_argument('--plan', help='Comma-separated scenarios, one pass for pilot runs')
    parser.add_argument('--interval', type=int, default=180)
    parser.add_argument('--report-copy', type=Path, help='New .txt file for a second local status view')
    args = parser.parse_args()
    if not 70 <= args.interval <= 900 or not 70 <= args.seconds <= 86400:
        parser.error('Use 70 to 900 seconds per run and up to one day total')
    plan = args.plan.split(',') if args.plan else []
    if any(kind not in (*SCENARIOS, 'readiness') for kind in plan):
        parser.error('Unknown scenario')
    root, tour = safe_root(args.root), safe_root(args.tour)
    out = args.out.resolve()
    if out.parent != root.parent or root == tour or out.exists():
        parser.error('Choose a fresh sibling of the first sandbox and distinct game copies')
    if args.report_copy:
        if args.report_copy.suffix.lower() != '.txt' or not args.report_copy.parent.is_dir():
            parser.error('Choose a fresh text report under an existing directory')
        with args.report_copy.open('x', encoding='utf8') as f:
            f.write('# Local game endurance\n')
    out.mkdir()
    marker = digest(DLL)
    pin = digest(FAKE)
    elapsed, rows = 0, []
    goal = len(plan)*args.interval if plan else args.seconds
    state = 'Running'
    try:
        for i, (kind, profile, players, cap, skew, seed) in enumerate(schedule(args.seed)):
            if elapsed >= goal:
                state = 'Finished with flags' if any(r['issues'] for r in rows) else 'Finished'
                break
            if (out/'STOP').exists():
                state = 'Stopped by request'
                break
            if digest(DLL) != marker or digest(FAKE) != pin or shutil.disk_usage(out).free < 8*1024**3:
                state = 'Stopped for build change or low disk space'
                break
            if plan:
                kind = plan[i]
                profile, players, cap, skew = 2, (4 if kind in ('crowd','reversals') else 2), 30, True
            interval = args.interval
            if not plan:
                if kind == 'trip':
                    interval *= 2
                interval = min(interval, goal-elapsed)
                if goal-elapsed-interval < 70:
                    interval = goal-elapsed
            folder = out/f'{i+1:03}-{kind}'
            report(out, rows, elapsed, goal, state, f'Active session {i+1} is {kind} for {interval} s.', marker, args.report_copy)
            copy = tour if kind in ('trip','trader','readiness','car') else root
            result = launch(copy, folder, kind, players, profile, skew, cap, seed, interval)
            rows.append(playback(folder, inspect(folder, result)))
            if any(k in result['issues'] for k in ('harness','native_fault','early_exit','missing_log',
                                                   'no_resources','duplicate_damage','incomplete_boot','stale_profile','admission_timeout','script_error')):
                state = 'Stopped on a critical finding'
                break
            elapsed += interval
            if len(rows) >= 3 and all('no_mission' in row['issues'] for row in rows[-3:]):
                state = 'Stopped after repeated missed missions'
                break
    except Exception as exc:
        state = 'Stopped on '+type(exc).__name__
    report(out, rows, elapsed, goal, state, '', marker, args.report_copy)
    print(state, elapsed, flush=True)
    return 0 if state == 'Finished' else 1


if __name__ == '__main__':
    raise SystemExit(main())
