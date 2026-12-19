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
    from . import stall_audit
else:
    from session_monitor import Monitor
    import stall_audit

REPO = Path(__file__).resolve().parents[1]
DLL = REPO / 'build/road-bench/Online Mod/overlay/dr_online.dll'
FAKE = REPO / 'target/fake_steam/steam_api.dll'
SEND_CLOCK = FAKE.parent/'send-clock/steam_api.dll'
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
            env.append(prefix+'TEST_GUEST_VOTE=0')
            if kind != 'car':
                env.append(prefix+'TEST_GUEST_CAR=1300')
            if kind in ('doors', 'reversals') and n < 4:
                env.append(prefix+'TEST_GUEST_DOOR=1')
                if kind == 'reversals':
                    env.append(prefix+'TEST_RAPID_RETURN=1')
            elif kind in ('combat', 'crowd', 'recovery', 'doors', 'reversals'):
                env += [prefix+'TEST_GUEST_WALK='+('still' if kind == 'combat' else str(randomizer.choice((400, 700, 1100)))),
                        prefix+'TEST_GUEST_MELEE=1']
            if kind == 'car' and n == 2:
                env.extend((prefix+'TEST_HOLD_CAR=1', prefix+'TEST_HOLD_DELAY=5500'))
        if kind in ('trip', 'car'):
            env.append(prefix+'TEST_ROAD_RAIN=1')
        if kind == 'trip':
            env.append(prefix+'TEST_WALK_OUT=1')
        if kind == 'trader':
            env += [prefix+'TEST_PROP_PATH=1', prefix+'TEST_PROP_INPUT=1', prefix+'TEST_NPC_CLICK=0:leave:hold']
            if n == 1:
                env.append(prefix+'TEST_OUTDOOR_RAIN=1')
    if kind == 'crowd' and players == 2 and profile == 0 and seed == 77502:
        env.append('2:DRTC_TEST_BASELINE_WALK=1')
    if kind == 'trip':
        # Use an indoor opening with a walkable entrance. Vehicle departures
        # have their own driver. Leave all subsequent road choices natural.
        actions += '|21500:road{ "events/stomach/multistory.df" $load-region to-mission }'
    if kind == 'doors':
        # Random openings can strand both walkers outdoors. Use the native
        # House on the Road region. No doors are forced open.
        actions += '|21500:road{ "events/inner/region/easyopen1.df" $load-region to-mission }'
    if kind in ('combat', 'crowd'):
        # Secondary walkers normally operate nearby doors and board the car.
        # A passenger can then end the mission before the second setup.
        env.extend(f'{seat}:DRTC_TEST_PRESS_ONLY=1' for seat in range(2, players+1))
    if kind in ('combat', 'crowd'):
        words = ATTACKS*4
        if kind == 'combat':
            empty = ATTACKS[1].replace('99 LOOT_BULLET', '0 LOOT_BULLET')
            words = (ATTACKS[0], ATTACKS[1], empty, ATTACKS[1])+words
        env.append('1:DRTC_TEST_GUEST_DROPS='+'|'.join(word+TARGET for word in words))
    if kind == 'car':
        env.extend(f'{n}:DRTC_TEST_ROAD_LABEL=1' for n in range(1, players+1))
        # The trader camp starts everyone on foot. The old P2-only boarding
        # left P3 and P4 outside, so a valid Stay vote prevented the D1 exit.
        # Start aboard, have P1 get out, then rejoin while P2 holds drive.
        actions += ('|21500:road{ "events/exterior/region/restsmall.df" $load-region to-mission }'
                    '|28000:car-get-out|35000:mission.vehicle@ player .enter')
        env.extend(('1:DRTC_TEST_SUMMARY_OK=observe', '1:DRTC_TEST_VOTE_CLICKS=1700:0'))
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
        # Keep P1 on a different trader while P2 displays a page and acts.
        # Even a one-trader camp can still exercise the guest on index zero.
        actions += ('|38000:!npc-state|39000:!npc-talk 0 1|41000:!npc-talk 1 0'
                    '|42000:!npc-state|43500:!npc-state|47500:!npc-state'
                    '|49000:!npc-leave|52000:!npc-state')
        env.append('1:DRTC_TEST_GUEST_DROPS='+'|'.join((CHAIR, CHAIR)))
    if fps == 30:
        env.append('1:DRTC_TEST_RENDER_30=1')
    return actions, ';'.join(env)


def open_door_fixture(actions, env):
    # Use only on an explicit isolated two-seat reversal diagnostic. Execute
    # once at P2's first in-mission setup, independent of title/load time.
    if 'DRTC_TEST_GUEST_DROPS=' in env or '2:DRTC_TEST_RAPID_RETURN=1' not in env:
        raise ValueError('Door fixture needs a dedicated reversal driver')
    define = ('|17000:: dr-qa-open map{ tile@ dup .id@ TILE_LINK_DOOR = '
              'if 0 swap .set-state else drop then } ;')
    visit = "map{ 0 0 w 1- h 1- ' dr-qa-open boxcall }"
    return actions + define, env + ';1:DRTC_TEST_GUEST_DROPS=' + visit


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


def verify_script_recipe(root, overlay):
    # The bench injects a DLL, but the sandbox prepares scripts using its
    # own overlay. Refuse stale scripts before creating or replacing profiles.
    expected = digest(overlay/'script-edits.json')
    if digest(root/'Online Mod/overlay/script-edits.json') != expected:
        raise ValueError("Sandbox script recipe differs from the bench build")
    return expected


def collection_history(origin):
    """Count addon observations, without inferring the stage or saving raw log text."""
    path = origin/'dr-rare-unlocks.log'
    rows = empty = 0
    if path.is_file():
        with path.open(errors='replace') as stream:
            for line in stream:
                entry = re.search(r'Collection ready: [0-9]+ rare characters, ([0-9]+) perks, ([0-9]+) traits', line)
                if entry:
                    rows += 1
                    if not empty and entry.groups() == ('0', '0'):
                        empty = rows
    return dict(rows=rows, first_empty=empty or None)


def first_script_error(origin):
    # Keep the first interpreter failure, never raw trace strings. The
    # title and recruit errors that follow a failed dictionary are secondary.
    for native in sorted(origin.glob('dr2c_log*.txt')):
        with native.open(errors='ignore') as stream:
            for line in stream:
                # Game logs can prefix errors with a colour byte. An
                # interpreter failure can leave the process running.
                if 'ERROR: not found at' not in line:
                    if 'ERROR: compile only' in line:
                        return 'compile_only'
                    if 'ERROR: INVALID TYPE' in line:
                        return 'invalid_type'
                    if 'RISKY CODE' in line:
                        return 'risky_code'
                    if 'ERROR:' in line:
                        return 'native_error'
                    continue
                if ' drqa-' in line:
                    return 'qa_word_missing'
                if '.overlap_id@' in line:
                    return 'overlap'
                if ' lt ' in line and 'Sycamore_workbench.df' in line:
                    return 'workbench-lt'
                if ' nip ' in line and 'Sycamore_workbench.df' in line:
                    return 'workbench-nip'
                if ' drop ' in line and 'charmisc.df' in line:
                    return 'charmisc-drop'
                if 'trader-camp-shared.df' in line and re.search(r'not found at\s*"\s*//\s*"', line):
                    return 'trader-comment'
                if 'dr-title-news' in line:
                    return 'title'
                return 'missing_word'
    return None


def script_context(origin):
    """Describe only the first failure. Never include player data or trace text."""
    for native in sorted(origin.glob('dr2c_log*.txt')):
        with native.open(errors='ignore') as stream:
            for line in stream:
                if 'ERROR:' not in line and 'RISKY CODE' not in line:
                    continue
                match = re.search(r'\bon line (\d{1,7})\b', line)
                frames = []
                # A secondary error (often a missing title word) must not
                # supply the stack for an earlier registration failure.
                for _ in range(32):
                    frame = stream.readline(4096)
                    if not frame or 'ERROR:' in frame or 'RISKY CODE' in frame:
                        break
                    if frame.strip() == 'CALL TRACE:':
                        continue
                    if ': ' not in frame or not frame.strip().startswith('<'):
                        break
                    frames.append(frame.rsplit(': ', 1)[1].strip())
                nested = 'evaluate' in frames
                context = 'unknown'
                if nested:
                    context = 'evaluation'
                    for token, kind in (('$get', 'local_read'), ('$set', 'local_write')):
                        # The native trace names the failing token first,
                        # then prints the caller before its evaluate frame.
                        if (token, 'evaluate') in zip(frames, frames[1:]):
                            context = kind
                            break
                elif '$loadfile' in frames:
                    context = 'file_load'
                return dict(line=int(match[1]) if match else None, context=context,
                            trace_depth=len(frames))
    return None


def verified_send_clock(game, seat, expected_sha):
    note = game/f'fake_steam_{seat}.log'
    dll = game/'steam_api.dll'
    return (note.is_file() and dll.is_file() and digest(dll) == expected_sha
            and 'simulation clock: send-us' in note.read_text(errors='ignore'))


def verify_network_controls(binary):
    for key in (b'DRTC_FAKE_LAG_MS', b'DRTC_FAKE_JITTER_MS', b'DRTC_FAKE_LOSS_PCT'):
        if key not in binary:
            raise ValueError('Simulator lacks network controls. Rebuild tests/fake_steam before timing runs.')


def launch(root, out, kind, players, profile, asymmetric, fps, seed, seconds, *, door_fixture=False, send_clock=False):
    if door_fixture and (kind != 'reversals' or players != 2):
        raise ValueError('Door fixture requires two seats and reversals')
    root = safe_root(root)
    recipe_sha = verify_script_recipe(root, DLL.parent)
    simulator = SEND_CLOCK if send_clock else FAKE
    verify_network_controls(simulator.read_bytes())
    simulator_sha = digest(simulator)
    if send_clock and b'simulation clock: send-us' not in simulator.read_bytes():
        raise ValueError("Expected the send-clock fake Steam build")
    out.mkdir()
    actions, env = environment(kind, players, profile, asymmetric, fps, seed, root/'fake-clip.txt')
    if door_fixture:
        actions, env = open_door_fixture(actions, env)
    marker = secrets.token_hex(16)
    cmd = ['powershell.exe', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File',
           str(REPO/'tests/two_copies.ps1'), '-Root', str(root), '-Dll', str(DLL), '-Players', str(players),
           '-Seconds', str(seconds), '-SkipTutorial', '-FailOnCrash', '-MeasureResources', '-Background', '-IsolateSeats', '-RunMarker', marker,
           '-Shots', str(out/'shot'), '-HostEval', actions, '-Env', env]
    if send_clock:
        cmd.append('-SendClock')
    with stall_audit.witness(out):
        proc = subprocess.run(cmd, env=dict(os.environ, SDL_AUDIODRIVER='dummy', DRTC_NO_UPDATE_CHECK='1'),
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                              creationflags=subprocess.CREATE_NO_WINDOW)
    record = dict(scenario=kind, players=players, profile=profile, asymmetric=asymmetric,
                  cap_interval=fps == 30, seed=seed, seconds=seconds, exit=proc.returncode,
                  recipe_sha=recipe_sha, simulator_sha=simulator_sha,
                  simulation_clock='send-us' if send_clock else 'poll-ms')
    if kind == 'car':
        record['road_label_probe'] = True
    if door_fixture:
        record['door_fixture'] = 'open-p2'
    for n in range(1, players+1):
        origin = root/f'profile_{n}/.madgarden/DR2C'
        # An early launcher failure may leave the previous profile intact.
        token = root/f'profile_{n}/run.id'
        if not token.is_file() or token.read_text(encoding='ascii').strip() != marker:
            record.setdefault('stale_profiles', []).append(n)
            continue
        if send_clock:
            if not verified_send_clock(root/f'profile_{n}/game', n, simulator_sha):
                record.setdefault('unverified_clocks', []).append(n)
        record.setdefault('collections', {})[str(n)] = collection_history(origin)
        error = first_script_error(origin)
        if error:
            record.setdefault('script_errors', {})[str(n)] = error
            record.setdefault('script_contexts', {})[str(n)] = script_context(origin)
        for name in ('online.log', 'anim_log.csv', 'net_telemetry.csv'):
            path = origin/name
            if path.exists():
                shutil.copyfile(path, out/f'{path.stem}_p{n}{path.suffix}')
    return record


def check_readiness(folder, result, issues):
    with (folder/'anim_log_p1.csv').open() as source:
        changes = [(int(row[1]), int(row[4])) for row in csv.reader(source)
                   if len(row) == 6 and row[2] == 'ranged-ready']
    # Multiple empty intervals are possible. In particular the last round
    # after a refill may run out before a subsequent inventory update.
    states = []
    for stamp, stock in changes:
        if stock < 0 or (states and stamp < states[-1][0]):
            issues.append('invalid_inventory_trace')
            return
        if not states or bool(stock) != states[-1][1]:
            states.append((stamp, bool(stock)))
    if len(states) < 3 or not states[0][1]:
        issues.append('missing_inventory_change')
        return
    counters = dict(before=0, dry=0, after=0, empty_presses=0,
                    early_empty_presses=0, early_empty_predictions=0)
    windows = [dict(loaded=loaded, presses=0, predictions=0) for _, loaded in states]
    import bisect
    stamps = [t for t, _ in states]
    with (folder/'anim_log_p2.csv').open() as source:
        for row in csv.reader(source):
            if len(row) != 6 or row[2] not in ('press-state', 'own_swing'):
                continue
            t = int(row[1])
            i = bisect.bisect_right(stamps, t)-1
            if i < 0:
                continue
            press = row[2] == 'press-state'
            if not press and not int(row[3]):
                continue
            window = windows[i]
            window['presses' if press else 'predictions'] += 1
            early = t-stamps[i] < 300000
            if not window['loaded']:
                if early:
                    counters['early_empty_presses' if press else 'early_empty_predictions'] += 1
                else:
                    counters['empty_presses' if press else 'dry'] += 1
            elif not press:
                if not i:
                    counters['before'] += 1
                elif not early:
                    counters['after'] += 1
    result['readiness'] = dict(counters, windows=windows)
    if counters['early_empty_predictions']:
        issues.append('inventory_transition_review')
    if counters['dry'] or not all(counters[k] for k in ('before', 'after', 'empty_presses')):
        issues.append('check_readiness')
    elif not windows[1]['presses'] or not windows[2]['predictions']:
        issues.append('readiness_window_missing')


def combat_coverage(folder, result, issues):
    """Attribute a phase to the designated participant and its own time window.
    Clocks are shared only in the local fake-Steam lab. A cue alone is not damage.
    """
    phases = []
    for line in (folder/'online_p1.log').read_text(errors='replace').splitlines():
        stamp, sep, script = line.partition(' test: dropped for P2: ')
        if sep and stamp.isdecimal():
            kind = ('melee' if script.startswith(ATTACKS[0]) else
                    'shot' if script.startswith(ATTACKS[1]) else 'other')
            phases.append((int(stamp)*1000, kind))
        elif 'MISSION SUMMARY' in line and line.split(' ')[0].isdecimal():
            phases.append((int(line.split(' ')[0])*1000, 'other'))
    stats = {k:dict(setups=0,cues=0,damage=0) for k in ('melee','shot')}
    # Only the instrumented host emits this P2 marker. Older captures have
    # unknown eligibility. Never treat an animation start as a damage receipt.
    eligibility = dict(filtered=0, unfiltered=0)
    for _, kind in phases:
        if kind in stats:
            stats[kind]['setups'] += 1
    for seat in (1,2):
        index = -1
        with (folder/f'anim_log_p{seat}.csv').open('rb') as source:
            for line in source:
                if seat == 1:
                    if line.startswith(b'E,') and b',host-use-filter,' in line:
                        fields = line.rstrip().split(b',')
                        if len(fields) == 6 and fields[2] == b'host-use-filter' and fields[4] == b'23':
                            t = int(fields[1])
                            while index+1 < len(phases) and phases[index+1][0] <= t:
                                index += 1
                            if index >= 0 and phases[index][1] == 'shot' and t >= phases[index][0]+300000:
                                eligibility['filtered' if int(fields[3]) & 0x1000 else 'unfiltered'] += 1
                        continue
                    if not line.startswith(b'D,'):
                        continue
                    fields = line.rstrip().split(b',')
                    if len(fields)!=15 or fields[5]!=b'2' or fields[14]!=b'1' or not int(fields[8]):
                        continue
                    if max(0,int(fields[12]))<=max(0,int(fields[13])):
                        continue
                    ranged, key = fields[6], 'damage'
                else:
                    if not line.startswith(b'E,') or b',local-cue,' not in line:
                        continue
                    fields = line.rstrip().split(b',')
                    if len(fields)!=6 or fields[2]!=b'local-cue':
                        continue
                    ranged, key = fields[4], 'cues'
                while index+1<len(phases) and phases[index+1][0]<=int(fields[1]):
                    index += 1
                if index<0 or ranged not in (b'0',b'1'):
                    continue
                kind = 'shot' if ranged==b'1' else 'melee'
                if phases[index][1]==kind:
                    stats[kind][key] += 1
    result['combat_phases'] = stats
    result['stocked_p2_presses'] = eligibility
    if eligibility['filtered'] and not eligibility['unfiltered']:
        issues.append('only_filtered_shot_presses')
    for kind, phase in stats.items():
        if not phase['setups']:
            issues.append('incomplete_'+kind+'_setup')
            continue
        if not phase['cues']:
            issues.append('no_ranged_cue' if kind=='shot' else 'no_melee_cue')
        if not phase['damage']:
            issues.append('no_'+kind+'_damage')


def door_fixture_coverage(host, guest):
    """Require a post-setup return trip. Both logs share the bench clock."""
    setup = re.findall(r"^(\d+) test: dropped for P2: .*' dr-qa-open boxcall", host, re.M)
    if len(setup) != 1:
        return False
    start = int(setup[0])
    moves = [(int(t), a, b) for t, a, b in re.findall(
        r'^(\d+) test: host P2 room (\d+) -> (\d+)', host, re.M) if int(t) >= start]
    target = None
    previous = None
    cursor = 0
    for line in guest.splitlines():
        site = re.match(r'^(\d+) test: door walk target .* enterable (\d+) .* room (\d+) sites ', line)
        if site:
            stamp, ok, room = site.groups()
            target = (room, int(stamp)) if ok == '1' and int(stamp) >= start else None
            continue
        ack = re.match(r'^(\d+) test: door prediction confirmed (\d+) -> (\d+) input ', line)
        if not ack:
            continue
        stamp, a, b = ack.groups()
        now = int(stamp)
        while cursor < len(moves) and moves[cursor][0] < now - 1000:
            cursor += 1
        if target and target[0] == a and a != b:
            for i in range(cursor, len(moves)):
                t, src, dst = moves[i]
                if t > now:
                    break
                if t >= target[1] and (src, dst) == (a, b):
                    if previous == (i-1, b, a):
                        return True
                    previous = (i, a, b)
                    cursor = i+1
                    break
        target = None
    return False


def script_phase(log):
    # The registration guard can also print a startup warning immediately
    # after a reload failure. Keep the first failure and its observed phase.
    for line in log.splitlines():
        if 'Online disabled: incomplete game scripts' in line:
            if 'during reload' in line:
                return 'reload'
            if 'at startup' in line:
                return 'startup'
            break
    return 'unknown'


def recovery_camera(cameras, epoch, room, cut_ms, end_ms):
    """Cover the full hold including the late replacement scene, then a second of play."""
    import math
    first, stop = cut_ms*1000, end_ms*1000
    metrics = {}
    for name, start, end in (('hold', first, stop), ('resume', stop, stop+1000000)):
        peak = gap = count = 0
        covered = True
        for left, right in zip(cameras, cameras[1:]):
            if right[0] < start or left[0] >= end:
                continue
            dt = right[0]-left[0]
            gap = max(gap, dt)
            if (not 0 < dt <= 50000 or left[1:3] != (epoch, room) or
                    right[1:3] != (epoch, room) or left[5] or right[5]):
                covered = False
                continue
            step = math.hypot(right[3]-left[3], right[4]-left[4])
            if not math.isfinite(step):
                covered = False
                continue
            peak = max(peak, step)
            count += 1
        covered = bool(covered and count and cameras[0][0] <= start and cameras[-1][0] >= end)
        metrics[name] = dict(covered=covered, steps=count, peak_px=round(peak, 3) if count else None,
                             longest_ms=gap/1000)
    return metrics


def recovery_issues(proof):
    """Keep the overall gate strict while distinguishing a restore from later actions."""
    flags = []
    if not proof.get('restored'):
        flags.append('no_recovery')
    for seat in proof.get('seats', []):
        if seat.get('covered_by_ballot'):
            flags.append('recovery_vote_occlusion')
        if seat.get('control_restored') and not seat['verified'] and (
                not seat.get('covered_by_ballot') or seat.get('unresolved') or seat.get('unpolled')):
            flags.append('recovery_press_review')
        if seat.get('duplicate') or seat.get('orphan'):
            flags.append('recovery_input_mismatch')
        windows = seat.get('camera', {})
        if not windows and not seat.get('control_restored'):
            continue
        if any(not windows.get(key, {}).get('covered') for key in ('hold', 'resume')):
            flags.append('recovery_camera_incomplete')
        if any((w.get('peak_px') or 0) > 3 for w in windows.values()):
            flags.append('recovery_camera_review')
    return sorted(set(flags))


def retained_ballot_timing(data, cut, start, stop):
    """Guest timing only. A continuous vote does not prove world recovery."""
    def times(pattern):
        return [int(v) for v in re.findall(r'(?m)^(\d+) test: '+pattern, data)]
    kept = times('retained ballot on reconnect')
    matches = times('recovery scene matched')
    panels = [(int(t), on, int(vote), visible) for t, on, vote, visible in re.findall(
        r'(?m)^(\d+) test: panel modal ([01]) .*? prompt (\d+) displayed ([01])', data)]
    if len(kept) != 1 or len(matches) != 1 or not cut < kept[0] <= start < stop:
        return None
    previous = [row for row in panels if row[0] < cut]
    later = [row for row in panels if row[0] >= cut]
    if not previous or not later or 'recovery scene differed' in data:
        return None
    _, on, vote, visible = previous[-1]
    closed, _, next_vote, shown = later[0]
    if (not vote or on != '1' or visible != '1' or next_vote or shown != '0'
            or not stop < closed <= matches[0]):
        return None
    picks = times(r'vote '+str(vote)+r' clicked [0-7] at \d+ ms \(1\)')
    return dict(ballot=vote, closed_after_resume_ms=closed-stop,
                scene_after_close_ms=matches[0]-closed,
                guest_clicks=sum(stop <= t < closed for t in picks))


def expiry_context(samples, identity, expired):
    """Nearest own-motion snapshot only. Never score an expired press as applied."""
    counts = dict(blocked=0, clear=0, unknown=0)
    for at in expired:
        nearest = min(samples, key=lambda r: abs(r[0]-at), default=None)
        if not nearest or abs(nearest[0]-at) > 17000 or nearest[1] != identity or not nearest[2] & 16:
            counts['unknown'] += 1
        else:
            counts['blocked' if nearest[2] & 4 else 'clear'] += 1
    return counts


def ballot_window(data, cut, stop, owner=False):
    """Only use a single continuously displayed vote spanning the hold."""
    field = 'ballot' if owner else 'prompt'
    rows = [(int(t), int(on), int(v), int(show)) for t, on, v, show in re.findall(
        r'(?m)^(\d+) test: panel modal ([01]) .*? '+field+r' (\d+) displayed ([01])', data)]
    before = [r for r in rows if r[0] < cut]
    if not before:
        return None
    opened, active, vote, shown = before[-1]
    if not active or not vote or (not owner and not shown):
        return None
    for t, on, v, visible in rows:
        if t < cut:
            continue
        if v and v != vote:
            return None
        if not on or (not owner and not visible):
            if stop < t and (owner or not v):
                return vote, opened, t
            return None
    return None


def vehicle_context(host, seat, rejected):
    """Relate expired input to the last logged seat transition on this PC.

    Text timestamps are coarser than the animation clock. Avoid deciding
    which side of the transition a press was on inside one clock quantum.
    Counts describe timing only and never excuse a missed press.
    """
    counts = dict(riding=0, recently_exited=0, transition=0, other=0)
    events = [(int(t)*1000, state) for t, state in re.findall(
        rf'(?m)^(\d+) P{seat+1} (is in|left) the vehicle\b', host)]
    for t in sorted(rejected):
        if any(abs(t-at) <= 16000 for at, _ in events):
            counts['transition'] += 1
            continue
        prior = max(((at, state) for at, state in events if at <= t), default=None)
        if prior and prior[1] == 'is in':
            counts['riding'] += 1
        elif prior and t-prior[0] <= 500000:
            counts['recently_exited'] += 1
        else:
            counts['other'] += 1
    return counts


def recovery_proof(folder, players):
    """One scripted P2 interruption. Connection sequence numbers can restart."""
    def log(n):
        return (folder/f'online_p{n}.log').read_text(errors='replace')

    def times(data, text):
        return [int(t) for t in re.findall(r'(?m)^(\d+) test: '+text, data)]

    def trace(n):
        with (folder/f'anim_log_p{n}.csv').open(encoding='ascii') as stream:
            for line in stream:
                if line.startswith(('E,', 'IM,', 'C,G,')):
                    yield line.rstrip().split(',')

    proof = dict(verified=False, seats=[])
    host = log(1)
    cuts = times(host, 'disconnecting P2 for reserved-seat recovery')
    if len(cuts) != 1:
        return proof
    clocks = []
    for n in range(1, players+1):
        data = log(n)
        begin = times(data, 'resume countdown started')
        end = times(data, 'recovery hold ended')
        if (len(begin) != 1 or len(end) != 1 or not cuts[0] < begin[0] < end[0] or
                'recovery scene differed' in data):
            return proof
        clocks.append((begin[0], end[0]))
    proof['countdown_ms'] = [stop-start for start, stop in clocks]
    # Only the host decides when the simulation continues. Guests receive
    # two separate messages, so their elapsed times include network jitter.
    if not 5000 <= proof['countdown_ms'][0] <= 5250 or any(
            abs(ms-5000) > 500 for ms in proof['countdown_ms'][1:]):
        return proof
    start, stop = clocks[0]
    # Use the middle of the freeze as a boundary, away from in-flight
    # packets and the quantization of GetTickCount64 in the text logs.
    boundary = (start+stop)*500
    windows = [ballot_window(log(n), cuts[0], clocks[n-1][1], n == 1)
               for n in range(1, players+1)]
    shared_vote = (all(windows) and len({v[0] for v in windows}) == 1 and
                   all(abs(v[2]-windows[0][2]) <= 1000 for v in windows))
    poses, inputs, starts = {}, {}, {}
    input_flags = {}
    # A pending decision can span a simulation freeze. Preserve evidence
    # of a matching pre-cut input until its first terminal disposition.
    pending, delayed, rejects = {}, {}, {}
    for row in trace(1):
        if row[0] == 'IM' and row[1] == 'H':
            t, seat = int(row[2]), int(row[4])
            poses.setdefault(seat, []).append((t, tuple(map(int, row[3:8])), int(row[8])))
            if len(row) > 15:
                input_flags.setdefault(seat, []).append((t, tuple(map(int, row[3:8])), int(row[15])))
        elif row[0] == 'E' and row[2] in ('host-edge', 'host-start', 'edge-unpolled'):
            t, key, accepted = int(row[1]), int(row[3]), int(row[5])
            seat, press = (key >> 8)-1, key & 255
            if row[2] == 'host-edge':
                pending[key] = t
                continue
            edge = pending.pop(key, None)
            if t < boundary:
                continue
            if row[2] == 'edge-unpolled':
                rejects.setdefault(seat, []).append((t, press))
                continue
            if (not accepted and edge is not None and
                    -30_000 <= cuts[0]*1000-edge <= 180_000 and
                    0 <= t-stop*1000 <= 150_000):
                delayed.setdefault(seat, []).append((edge, press, t))
            else:
                starts.setdefault(seat, []).append((t, press, accepted))
        elif row[0] == 'E' and row[2] in ('input-arrive', 'input-apply') and int(row[1]) >= boundary:
            t, tag = int(row[1]), row[2]
            a, b, c = map(int, row[3:6])
            if tag in ('input-arrive', 'input-apply') and b:
                inputs.setdefault((c, a, b), {}).setdefault(tag, t)

    for n in range(2, players+1):
        result = dict(process=n, verified=False)
        proof['seats'].append(result)
        owners, motion, sent, echoes, presses = set(), [], {}, {}, []
        earlier = []
        cameras = []
        for row in trace(n):
            if row[0] == 'C':
                cameras.append((*map(int, row[2:5]), *map(float, row[5:7]), int(row[10])))
            elif row[0] == 'IM' and row[1] == 'G':
                motion.append((int(row[2]), tuple(map(int, row[3:8])), int(row[8])))
            elif row[0] == 'E' and row[2] in ('input-send', 'input-echo', 'press-state', 'local-seat'):
                t, tag = int(row[1]), row[2]
                a, b, c = map(int, row[3:6])
                if tag == 'local-seat':
                    owners.add(a)
                if t < boundary:
                    if tag == 'press-state':
                        earlier.append((t, a))
                    continue
                if tag == 'input-send':
                    sent.setdefault((a, b), []).append(t)
                elif tag == 'input-echo':
                    echoes.setdefault((a, b), t)
                elif tag == 'press-state':
                    presses.append((t, a))
        if len(owners) != 1:
            continue
        seat = result['seat'] = owners.pop()
        if seat not in range(1, players):
            continue
        vote = windows[n-1] if shared_vote else None
        if seat == 1:
            guest_log = log(n)
            retained = retained_ballot_timing(guest_log, cuts[0], *clocks[n-1])
            if retained:
                result['retained_ballot'] = retained
            matches = times(guest_log, 'recovery scene matched')
            if vote:
                if not retained or retained['ballot'] != vote[0] or retained['scene_after_close_ms'] > 1000:
                    continue
                result['restore_after_vote_ms'] = retained['scene_after_close_ms']
            else:
                if len(matches) != 1 or not cuts[0] <= matches[0] <= clocks[n-1][0]:
                    continue
                result['restore_ms'] = matches[0]-cuts[0]

        def edges(samples):
            left = next((r for r in reversed(samples) if r[0] < boundary), None)
            right = next((r for r in samples if r[0] >= boundary), None)
            return left, right
        before, after = edges(poses.get(seat, []))
        old, new = edges(motion)
        if not all((before, after, old, new)):
            continue
        if not (old[1] == new[1] == before[1] == after[1] and new[1][1] == seat):
            continue
        result.update(identity=new[1], host_ticks=[before[2], after[2]], guest_ticks=[old[2], new[2]])
        result['camera'] = recovery_camera(cameras, new[1][0], new[1][2], cuts[0], clocks[n-1][1])
        if not (0 <= after[2]-before[2] <= 1 and old[2] <= new[2] and
                0 <= new[2]-after[2] <= 60 and
                abs(before[0]-(windows[0][1] if vote else cuts[0])*1000) <= 500000 and
                abs(after[0]-(windows[0][2] if vote else stop)*1000) <= 500000 and
                abs(old[0]-(vote[1] if vote else cuts[0])*1000) <= 1000000 and
                abs(new[0]-(vote[2] if vote else stop)*1000) <= 1000000):
            continue

        # An ack repeated by playback is not a second application of an
        # action. Require a fresh end-to-end chain on this exact seat.
        chains = []
        for (ep, seq), stamps in sent.items():
            if len(stamps) != 1 or ep != new[1][0]:
                continue
            path = inputs.get((seat, ep, seq), {})
            arrive, apply = path.get('input-arrive'), path.get('input-apply')
            echo = echoes.get((ep, seq))
            if vote and stamps[0] < vote[2]*1000:
                continue
            if arrive and apply and echo and stamps[0] <= arrive <= apply <= echo:
                chains.append((apply, echo))
        result['control_chains'] = len(chains)
        if not chains:
            continue
        if vote:
            result['covered_by_ballot'] = vote[0]
            result['first_apply_after_vote_ms'] = round(min(chains)[0]/1000-vote[2], 3)
        result['first_apply_ms'] = round(min(chains)[0]/1000-stop, 3)
        # The press counter is eight bits. Match by time and seat, never
        # across the reconnect or across a later wrap of that counter.
        seen, orphan, duplicate = set(), 0, 0
        prior = set()
        for edge, press, at in delayed.get(seat, []):
            matches = [t for t, p in earlier if p == press and 0 <= edge-t <= 2_000_000]
            if len(matches) != 1 or matches[0] in prior or any(p == press and t <= at for t, p in presses):
                orphan += 1
            else:
                prior.add(matches[0])
        result['pre_hold_rejections'] = len(prior)
        for at, press, _ in starts.get(seat, []):
            candidates = [t for t, p in presses if p == press and 0 <= at-t <= 2000000]
            if len(candidates) != 1:
                orphan += 1
            elif candidates[0] in seen:
                duplicate += 1
            else:
                seen.add(candidates[0])
        # Count drops separately. They remain a review condition, never a
        # successful input, even if the game correctly withheld an attack.
        dropped = set()
        expired = []
        for at, press in rejects.get(seat, []):
            matches = [t for t, p in presses if p == press and 0 <= at-t <= 2_000_000]
            if len(matches) != 1:
                orphan += 1
            elif matches[0] in seen or matches[0] in dropped:
                duplicate += 1
            else:
                dropped.add(matches[0])
                expired.append(at)
        if expired:
            result['unpolled_vehicle_context'] = vehicle_context(host, seat, expired)
            result['unpolled_input_context'] = expiry_context(input_flags.get(seat, []), new[1], expired)
        result.update(presses=len(presses), evaluated=len(seen), duplicate=duplicate, orphan=orphan,
                      unpolled=len(dropped), unresolved=len(presses)-len(seen)-len(dropped))
        latency = result['first_apply_after_vote_ms'] if vote else result['first_apply_ms']
        result['control_restored'] = -16 <= latency <= 2000
        # A panel hides the camera. Post-vote control evidence alone must
        # never grant a full unobstructed recovery pass.
        result['verified'] = bool(not vote and result['control_restored'] and seen and len(seen) == len(presses)
                                  and not orphan and not duplicate)
    seats = proof['seats']
    proof['restored'] = (all(x.get('control_restored') for x in seats) and
                         sorted(x['seat'] for x in seats) == list(range(1, players)))
    proof['verified'] = bool(proof['restored'] and all(x['verified'] for x in seats))
    return proof


def trader_dialogue(folder, players):
    """Match both scripted safe menus on the local fake Steam clock."""
    def log(n):
        return (folder/f'online_p{n}.log').read_text(errors='replace')

    host = log(1)
    def events(source, pattern):
        return [tuple(map(int, match.groups())) for match in re.finditer(
            r'(?m)^(\d+) test: npc-' + pattern, source)]

    proof = dict(verified=False, missing_target=host.count('npc-talk no eligible npc found'))
    sessions = {}
    for seat, name in enumerate(('host', 'guest')):
        opens = events(host, rf'safe open seat {seat} npc (\d+) session (\d+) rev 1\b')
        row = proof[name] = dict(opens=len(opens))
        if len(opens) != 1:
            continue
        start, npc, sid = opens[0]
        row.update(npc=npc, session=sid)
        endings = [(t, tag) for tag in ('left', 'finish', 'ended')
                   for t, in events(host, rf'safe {tag} seat {seat} session {sid}\b') if t >= start]
        if len(endings) != 1:
            continue
        end, row['outcome'] = endings[0]
        sessions[seat] = (start, end, sid)

    # A process index need not equal its game slot. Require one guest
    # to show and dismiss P2's session, with no stray menus on observers.
    viewers, seats = [], []
    for n in range(2, players+1):
        source = log(n)
        with (folder/f'anim_log_p{n}.csv').open(encoding='ascii') as trace:
            owners = {int(line.split(',')[3]) for line in trace
                      if line.startswith('E,') and ',local-seat,' in line}
        seats.append(next(iter(owners)) if len(owners) == 1 else 0)
        shown = events(source, r'safe guest-show session (\d+) rev (\d+)')
        if shown:
            viewers.append(n)
            if 1 in sessions and owners == {1}:
                start, end, sid = sessions[1]
                cleared = events(source, r'safe guest-cleared session (\d+) rev (\d+)')
                picks = events(source, r'safe auto-pick session (\d+) rev 1\b')
                if (all(s == sid for _, s, _ in shown) and shown[0][2] == 1 and
                        len(cleared) == len(picks) == 1 and cleared[0][1:] == shown[-1][1:] and
                        picks[0][1] == sid and start <= shown[0][0] <= picks[0][0] <= end and
                        max(picks[0][0], shown[-1][0]) <= cleared[0][0] and abs(cleared[0][0]-end) <= 2000):
                    proof['guest'].update(process=n, shown=shown[0][0], cleared=cleared[0][0],
                                          pages=len(shown), pick=picks[0][0])
    proof['viewers'], proof['seats'] = viewers, seats
    guest = proof['guest']
    if (sorted(seats) != list(range(1, players)) or len(sessions) != 2 or len(viewers) != 1 or
            'shown' not in guest or
            proof['host']['npc'] == guest['npc'] or proof['host']['outcome'] != 'left'):
        return proof
    start, end, sid = sessions[0]
    opened, closed, other = sessions[1]
    if not (sid != other and start < opened < closed < end):
        return proof
    samples = events(host, r'sample host=(\d+) guest=(\d+) visible=(\d+) safe=(\d+) vote=(\d+) tick=(\d+)')
    both = [tick for t, a, b, visible, safe, vote, tick in samples
            if guest['shown'] <= t < guest['pick'] and (a, b, visible, safe, vote) == (sid, other, 1, 1, 0)]
    proof['overlap_samples'] = len(both)
    proof['world_ticks'] = both[-1]-both[0] if both else 0
    proof['host_retained'] = any(max(closed, guest['cleared']) <= t < end and
                                 (a, b, visible, safe, vote) == (sid, 0, 1, 1, 0)
                                 for t, a, b, visible, safe, vote, _ in samples)
    proof['all_closed'] = any(t > end and (a, b, visible, safe, vote) == (0, 0, 0, 1, 0)
                              for t, a, b, visible, safe, vote, _ in samples)
    proof['verified'] = (not proof['missing_target'] and proof['world_ticks'] > 0 and
                         proof['host_retained'] and proof['all_closed'])
    return proof


def chair_releases(folder, players):
    # A setup command is not evidence of a drop. Require P2's button,
    # a native host read, an actual release and a detached guest draw.
    def events(n):
        with (folder/f'anim_log_p{n}.csv').open(encoding='ascii') as trace:
            for line in trace:
                if line.startswith('E,') and ',chair-' in line:
                    _, at, tag, obj, gen, value = line.split(',')
                    yield int(at), tag, int(obj), int(gen), int(value)
    host = list(events(1))
    results = []
    for n in range(2, players+1):
        presses = list(events(n))
        if not presses:
            continue
        for at, tag, obj, gen, button in presses:
            if tag != 'chair-press' or button not in (1, 2):
                continue
            record = dict(guest=n, object=obj, generation=gen, button=button, verified=False)
            results.append(record)
            history = [e for e in host if e[2:4] == (obj, gen)]
            attached = [e for e in history if e[1]=='chair-attach' and e[0]<=at]
            reads = [e for e in history if e[1]=='chair-read' and at<=e[0]<=at+2000000]
            if not attached or len(reads)!=1 or reads[0][4]!=button:
                continue
            read_at = reads[0][0]
            record['read_ms'] = (read_at-at)/1000
            releases = [e for e in history if e[1]=='chair-detach' and e[0]>=attached[-1][0]]
            if not releases or releases[0][4] or not read_at<=releases[0][0]<=read_at+1500000:
                continue
            released = releases[0][0]
            record['release_ms'] = (released-at)/1000
            held = None
            with (folder/f'anim_log_p{n}.csv').open(encoding='ascii') as trace:
                for line in trace:
                    if not line.startswith('J,G,'):
                        continue
                    row = line.split(',')
                    if len(row)!=11 or (int(row[5]), int(row[6]))!=(obj, gen):
                        continue
                    t, owner = int(row[2]), int(row[10])
                    if attached[-1][0]<=t<=read_at and owner==attached[-1][4]:
                        held = row[3:5]
                    if (released<=t<=released+1500000 and not owner and held==row[3:5]):
                        record.update(verified=True, draw_ms=(t-at)/1000,
                                      epoch=int(row[3]), room=int(row[4]))
                        break
    return results


def car_road_proof(logs):
    """Compare only road labels after driveout. Never include label contents."""
    pattern = re.compile(r'(?m)^(\d+) test: road label seq=(\d+) hash=([0-9a-f]{8}) gas=(\d+) portraits=(\d+)$')
    # Confirmation can start the vehicle inside a vote handler instead
    # of a car menu input. Older traces only have the direct ignition edge.
    exits = re.findall(r'(?m)^(\d+) test: vehicle departing$', logs[0])
    if not exits:
        exits = re.findall(r'(?m)^(\d+) test: ignition 1 -> 2 word 2$', logs[0])
    proof = dict(verified=False, driveouts=len(exits), guests=[])
    if not exits:
        return proof
    cut = int(exits[0])

    def samples(log):
        return {seq: (digest, gas, mask) for t, seq, digest, gas, mask in pattern.findall(log) if int(t) >= cut}

    host = samples(logs[0])
    proof['host_labels'] = len(host)
    for n, log in enumerate(logs[1:], 2):
        rows = samples(log)
        common = rows.keys() & host.keys()
        mismatches = sum(host[key] != rows[key] for key in common)
        proof['guests'].append(dict(process=n, matched=len(common)-mismatches, mismatch=mismatches,
                                    unmatched=len(rows)-len(common)))
    proof['verified'] = bool(proof['guests']) and all(
        g['matched'] and not g['mismatch'] and not g['unmatched'] for g in proof['guests'])
    return proof


def stop_transition_proof(host, guest):
    """Two-seat leave-behind control only. Compare the first deployed
    snapshot across the summary. A later team death is a separate event."""
    def parse(log):
        before, after = [], []
        summary = False
        roles = {}
        for line in log.splitlines():
            if re.match(r'^[0-9]+ test: panel modal 1 title "MISSION SUMMARY"', line):
                summary = True
            state = re.match(r'^[0-9]+ test: stop state ', line)
            if state:
                fields = line[state.end():].split()
                if len(fields) != 16 or any(not x.isascii() or not x.isdigit() or len(x) > 10 for x in fields):
                    return None
                row = tuple(map(int, fields))
                if not (0 < row[0] <= 0xffffffff and 0 < row[1] <= 0xffffffff and
                        row[2] <= 3 and max(row[3:10]) <= 65535 and max(row[10:]) <= 1025):
                    return None
                (after if summary else before).append(row)
            view = re.fullmatch(r'[0-9]+ test: stop view ([0-9]{1,10}) ([0-3]) ([01])', line)
            if summary and view:
                roles.setdefault(int(view[1]), (view[2], view[3]))
        first = next((r for r in before if r[2] == 3), None)
        if not first:
            return None
        # The immediate next mission must have a deployed snapshot. Do
        # not rescue a missing result with a later mission or a later death.
        epoch = next((r[0] for r in after if r[0] != first[0]), None)
        second = next((r for r in after if r[0] == epoch and r[2]), None)
        if not second:
            return None
        return first, second, roles.get(epoch) == ('0', '1')

    a, b = parse(host), parse(guest)
    if not a or not b:
        return dict(observed=False)
    first, second = a[:2]
    same = first[:3] == b[0][:3] and second[:3] == b[1][:3]
    if not same:
        return dict(observed=False, identity_mismatch=True)
    return dict(observed=True, p2_spectating=b[2], host_only=second[2] == 1,
                supplies_match=second[3:10] == b[1][3:10],
                slots_match=first[10:] == b[0][10:] and second[10:] == b[1][10:],
                p2_had_equipment=any(first[13:]),
                p2_slots_clear=not any(second[13:] + b[1][13:]))


def trip_exit_observed(log):
    """Require a native exit panel followed by the stop summary on this seat."""
    opened = False
    for title in re.findall(r'(?m)^[0-9]+ test: panel modal 1 title "([^"\r\n]+)"', log):
        if title in ('LEAVING', 'The Way Out'):
            opened = True
        elif opened and title == 'MISSION SUMMARY':
            return True
    return False


def leave_prompts(log):
    # Native text refreshes can report the same modal several times.
    events = re.findall(r'(?m)^([0-9]+) test: panel modal ([01]) title "LEAVING"', log)
    count = elapsed = 0
    opened = None
    for stamp, shown in events:
        if shown == '1' and opened is None:
            opened = int(stamp)
            count += 1
        elif shown == '0' and opened is not None:
            elapsed += max(0, int(stamp) - opened)
            opened = None
    return dict(count=count, completed_ms=elapsed, still_open=opened is not None)


def inspect(folder, result):
    seats, issues = [], []
    if result.get('unverified_clocks'):
        issues.append('unverified_clock')
    if result.get('stale_profiles'):
        issues.append('stale_profile')
    if result.get('script_errors'):
        issues.append('script_error')
    if any(data['first_empty'] for data in result.get('collections', {}).values()):
        issues.append('empty_collection')
    if result['exit']:
        issues.append('harness')
    for n in range(1, result['players']+1):
        path = folder/f'online_p{n}.log'
        trace = folder/f'anim_log_p{n}.csv'
        log = path.read_text(errors='replace') if path.exists() else ''
        if n == 1 and result.get('case') == 'A2':
            result['leave_prompts'] = leave_prompts(log)
            if result['leave_prompts']['count']:
                issues.append('baseline_interrupted')
        if 'Online disabled: incomplete game scripts' in log:
            issues.append('incomplete_boot')
            result.setdefault('script_phases', {})[str(n)] = script_phase(log)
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
        if result['scenario'] == 'trip':
            counts['trip_exit_observed'] = trip_exit_observed(log)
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
        counts['outdoor_rain_draws'] = len(re.findall(r'test: location rain 1000, drew [1-9]\d*\b', log))
        # Held input uses the real button path and bypasses the scripted pick log.
        # Verify the host executed the command and rain returned after entry.
        counts['engine_commands'] = len(re.findall(r'(?:test: P1|P[234]) car menu: car-(?:start|go)\b', log))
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
    # A cancelled start never exercised the scenario. Preserve any faults,
    # but don't turn missing gameplay into a list of independent game bugs.
    cancelled = 'admission_timeout' in issues
    if cancelled:
        issues = [i for i in issues if i not in ('no_mission','no_resources','join','early_exit')]
    if not cancelled and len(seats) == result['players'] and 'missing_log' not in issues:
        kind = result['scenario']
        def any_guest(key):
            return any(s.get(key) for s in seats[1:])
        if kind in ('doors','reversals') and not any_guest('door_confirmations'):
            issues.append('no_crossing')
        if kind == 'trip':
            if not all(s['trip_exit_observed'] for s in seats):
                issues.append('no_exit_vote_and_summary')
            if len(seats) == 2:
                host = (folder/'online_p1.log').read_text(errors='replace')
                if 'test: indoor split P1 in first room and P2 away' in host and 'test: stop state ' in host:
                    guest = (folder/'online_p2.log').read_text(errors='replace')
                    proof = result['stop_transition'] = stop_transition_proof(host, guest)
                    if not all(proof.values()):
                        issues.append('unverified_stop_transition')
        if kind == 'trader':
            if seats[0].get('dangerous_dialogue'):
                issues.append('dangerous_camp')
            dialogue = result['trader_dialogue'] = trader_dialogue(folder, result['players'])
            if any(not s['outdoor_rain_draws'] for s in seats[1:]):
                issues.append('outdoor_rain_unverified')
            if dialogue['missing_target']:
                issues.append('trader_target_missing')
            if not dialogue['verified']:
                issues.append('dialogue_incomplete')
            attempts = chair_releases(folder, result['players'])
            result['chair_releases'] = attempts
            complete = [r for r in attempts if r['verified']]
            seats[0]['throws'] = sum(r['button']==1 for r in complete)
            seats[0]['drops'] = sum(r['button']==2 for r in complete)
            if not (seats[0]['chair_scripts'] >= 2 and len(attempts)==2 and
                    [r['button'] for r in complete]==[2, 1] and
                    len({r['guest'] for r in complete})==1 and
                    len({(r['object'], r['generation']) for r in complete})==2):
                issues.append('props_incomplete')
        if kind == 'car':
            if result.get('road_label_probe'):
                logs = [(folder/f'online_p{n}.log').read_text(errors='replace') for n in range(1, result['players']+1)]
                proof = result['road_label_proof'] = car_road_proof(logs)
                if not proof['verified']:
                    issues.append('road_label_review')
            if not seats[0]['engine_commands']:
                issues.append('no_engine_command' if any_guest('car_menu') else 'no_car_menu')
            if not all(s['after_car'] for s in seats[1:]):
                issues.append('return_to_road_unverified')
        if kind == 'trip' and not any_guest('road_rain'):
            issues.append('no_guest_rain')
        if kind == 'recovery':
            try:
                result['recovery_proof'] = recovery_proof(folder, result['players'])
            except (OSError, IndexError, ValueError):
                result['recovery_proof'] = dict(verified=False)
                issues.append('trace_incomplete')
            proof = result['recovery_proof']
            issues.extend(recovery_issues(proof))
        if kind == 'crowd' and not any_guest('cues'):
            issues.append('no_cues')
        if kind == 'readiness':
            check_readiness(folder, result, issues)
        if result.get('door_fixture'):
            confirmed = door_fixture_coverage(*(folder.joinpath(f'online_p{n}.log').read_text(errors='replace')
                                                for n in (1, 2)))
            result['fixture_return_verified'] = confirmed
            if not confirmed:
                issues.append('unverified_door_fixture')
        if kind == 'combat':
            combat_coverage(folder, result, issues)
        if kind in ('combat', 'crowd'):
            gaps = result['shared_gaps'] = stall_audit.review(folder, result['players'])
            if gaps.get('count'):
                issues.append('shared_event_pause')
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
                if a[1:2] != (['H'] if n == 1 else ['G']) or len(a) not in ((11, 12) if n == 1 else (11,)):
                    continue
                # Older host rows end in a status field, not an owner.
                carrier = int(a[-1]) if n != 1 or len(a) == 12 else None
                objects.setdefault(tuple(map(int, a[3:7])), []).append(
                    (int(a[2]), tuple(map(float, a[7:10])), carrier))
        return objects
    host, shown = paths(1), paths(guest)
    results = []
    for key, track in host.items():
        moving = [(t, xyz, owner) for (_, before, _), (t, xyz, owner) in zip(track, track[1:])
                  if math.dist(before, xyz) > .2]
        if len(moving) < 5:
            continue
        actual = shown.get(key, [])
        record = dict(epoch=key[0], room=key[1], object=key[2], generation=key[3],
                      moving=len(moving), matched=0)
        def releases(samples):
            return [(t, before_owner, round(math.dist(before, xyz), 3))
                    for (prev, before, before_owner), (t, xyz, owner) in zip(samples, samples[1:])
                    if before_owner and owner == 0 and 0 < t-prev <= 50000]
        # Only compare a unique transition on both sides. A second pickup
        # or a draw gap can otherwise be mistaken for a release.
        h, g = releases(track), releases(actual)
        if len(h) == len(g) == 1 and h[0][1] == g[0][1] and 0 <= g[0][0]-h[0][0] <= 1500000:
            record['release'] = dict(host_step_px=h[0][2], guest_step_px=g[0][2],
                                     shown_ms=(g[0][0]-h[0][0])/1000)
        results.append(record)
        if not actual:
            continue
        times, coords, owners = zip(*actual)
        def nearest(t):
            j = bisect.bisect_left(times, t)
            if j and (j == len(times) or t-times[j-1] <= times[j]-t):
                j -= 1
            return j if abs(times[j]-t) <= 35000 else None

        best = float('inf')
        # Include missing observations in the score to avoid selecting a
        # spurious offset that only explains one endpoint of a throw.
        for delay in range(0, 901, 5):
            errors = []
            for at, xyz, _ in moving:
                j = nearest(at + delay*1000)
                if j is not None:
                    errors.append(math.dist(coords[j], xyz))
            score = sum(min(x, 32.) for x in errors)+32.*(len(moving)-len(errors))
            if errors and score < best:
                best = score
                errors.sort()
                record.update(matched=len(errors), fitted_ms=delay,
                              p95_px=round(errors[int(.95*(len(errors)-1))], 2),
                              max_px=round(errors[-1], 2))
        if not record['matched']:
            continue
        # Keep the original fit and warnings. Never re-fit phases separately
        # or discard a guest that was still carrying after the host let go.
        groups = {}
        for at, xyz, owner in moving:
            phase = 'unknown' if owner is None else 'carried' if owner else 'free'
            group = groups.setdefault(phase, dict(moving=0, errors=[]))
            group['moving'] += 1
            j = nearest(at + record['fitted_ms']*1000)
            if j is not None:
                group['errors'].append(math.dist(coords[j], xyz))
                if owner is not None and owners[j] != owner:
                    group['different_owner'] = group.get('different_owner', 0)+1
        for group in groups.values():
            errors = sorted(group.pop('errors'))
            group['matched'] = len(errors)
            if errors:
                group.update(p95_px=round(errors[int(.95*(len(errors)-1))], 2),
                             max_px=round(errors[-1], 2), over_5px=sum(x > 5 for x in errors))
        record['phases'] = groups
    return results


def observed_releases(attempts, traces):
    # A moving background prop must not stand in for either guest action.
    def identity(row):
        return tuple(row.get(key) for key in ('epoch', 'room', 'object', 'generation'))
    expected = {identity(item) for item in attempts if item.get('verified')}
    seen = {identity(item) for item in traces if item.get('release') and
            item.get('phases', {}).get('free', {}).get('matched', 0)}
    return len(expected) == 2 and all(None not in key for key in expected) and expected <= seen


def playback_flags(stats, proof, profile):
    flags = set()
    if (proof.get('missing_active_draw') or proof.get('unmarked_active_draw') or
            proof.get('orphan_active_draw')):
        flags.add('pose_coverage_review')
    if proof.get('samples',0) >= 100 and (proof['after'] < proof['before'] or
            proof['exact_after'] < proof['exact_before']):
        flags.add('pose_regression')
    # An early cue is speculative. Flag disagreement for trace review even
    # when every cue was drawn. It is not proof of a missing damage event.
    outcomes = stats.get('action_outcomes', {})
    if outcomes.get('0') or outcomes.get('2') or stats.get('actions_pending') or stats.get('actions_interrupted'):
        flags.add('action_review')
    if stats.get('unknown_actions') or stats.get('unmatched'):
        flags.add('unpaired')
    if stats.get('drawn_receive_draw', {}).get('p95', 0) >= 35:
        flags.add('slow_playback')
    corrections = stats.get('reconcile_px', {})
    if corrections.get('p95',0) > (1.5 if profile < 3 else 3):
        flags.add('movement_review' if corrections.get('n',100) >= 100 else 'movement_sample_review')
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
    if any(flag in result['issues'] for flag in ('missing_log', 'no_mission', 'admission_timeout')):
        return result
    flags = set(result['issues'])
    for n, seat in enumerate(result['seats'][1:], 2):
        try:
            stats = stages(folder, n)
            paired = paired_attacks(folder, n)
            if result['scenario'] == 'trader':
                traces = moving_props(folder, n)
                seat['moving_props'] = traces
                seat['both_releases_seen'] = observed_releases(result.get('chair_releases', []), traces)
                if not seat['both_releases_seen']:
                    flags.add('release_visibility_unverified')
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
            'action_ack_ms', 'actions_pending', 'actions_interrupted', 'actions_opened', 'action_outcomes', 'eligible_cues', 'presented_cues',
            'blend_px_s', 'residual_px', 'buffer_ms', 'scene_age_ms') if k in stats}
        seat['seat_source'] = stats['seat_source']
        if stats['seat'] is None:
            flags.add('input_seat_unknown')
        seat['agreement'] = paired.get('actor', {})
        seat['entry'] = paired.get('actor_entry', {})
        seat['pose'] = paired.get('pose', {})
        seat['pose_age_ms'] = paired.get('pose_age_ms', {})
        if 'view_states' in paired:
            seat['view_states'] = paired['view_states']
        seat['pose_fit'] = {k[4:]: v for k, v in paired.items() if k.startswith('fit_')}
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


def draw_review(data):
    # Fallback is a subset of the motion groups. Never sum it twice.
    fit = data.get('pose_fit', {})
    def total(key):
        return sum(fit.get(group, {}).get(key, 0) for group in ('turn', 'moving', 'still'))
    lines = []
    lost = total('lost')
    if lost:
        exact, mismatch = total('lost_exact_pose'), total('lost_mismatch')
        # Older summaries only recorded exact matches. Keep the rest ungraded.
        lines.append(f"The position estimate lost {lost} matches. Of those, {exact} matched the sampled "
                     f"host tick exactly, {mismatch} differed and {lost-exact-mismatch} lacked a classification.")
    pose = data.get('pose', {})
    if pose.get('draw_mismatch'):
        unit = "draw" if pose['draw_mismatch'] == 1 else "draws"
        lines.append(f"Counting active and idle poses, the countdown differed from the sampled tick "
                     f"on {pose['draw_mismatch']} {unit}. {pose.get('matches_previous_tick', 0)} matched the preceding tick.")
    return lines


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
            outcome = ('script reload failed' if 'reload' in r.get('script_phases', {}).values()
                       else 'script load failed before play')
            if 'native_fault' in r['issues']:
                outcome += ', native fault'
            # The full list of secondary symptoms stays in sessions.json.
        lines.append(f"| {i} | {r['scenario']} | {r['players']} | {delay} | {jitter} | {loss} | "
                     f"{r['asymmetric']} | {r['cap_interval']} | {total('door_confirmations')} | "
                     f"{total('door_rollbacks')} | {damage} | {outcome} |")
    for index, row in enumerate(rows, 1):
        if row.get('script_errors'):
            lines.append(f"Session {index} was not credited. Check interpreter initialization before diagnosing network or gameplay symptoms.")
        for seat, info in row.get('collections', {}).items():
            if info['first_empty']:
                ordinal = info['first_empty']
                lines.append(f'Session {index}, seat {seat} showed zero perks and traits at addon observation {ordinal}. Check script loading before grading gameplay.')
        for seat, error in row.get('script_errors', {}).items():
            phase = row.get('script_phases', {}).get(seat)
            stage = {'startup': 'startup', 'reload': 'reload'}.get(phase, 'loading')
            lines.append(f'Session {index}, seat {seat} failed during script {stage} ({error}).')
            info = row.get('script_contexts', {}).get(seat)
            if info:
                lines.append(f"First interpreter error at line {info['line'] or 'unknown'} "
                             f"in {info['context']} with {info['trace_depth']} captured frames.")
        for seat, data in enumerate(row['seats'], 1):
            if data.get('door_rollbacks'):
                lines.append(f"Session {index}, seat {seat} recorded {data.get('timeouts',0)} door timeouts, "
                             f"{data.get('refusals',0)} refusals and {data.get('spectator_changes',0)} spectator changes.")
            pose = data.get('pose', {})
            views = data.get('view_states', {})
            if views.get('backdrop_zombies'):
                lines.append(f"Session {index}, seat {seat} separately recorded {views['backdrop_zombies']} "
                             f"zombie draws on the game-over backdrop, {views['backdrop_active']} active. "
                             "These held draws are ungraded.")
            if pose.get('guest_draws'):
                unknown = sum(pose.get(k, 0) for k in ('missing_active_draw', 'unmarked_active_draw', 'orphan_active_draw'))
                if unknown:
                    lines.append(f"Session {index}, seat {seat} had {unknown} active zombie draws without a reference, "
                                 f"including {pose.get('active_past_host_epoch_trace', 0)} beyond the host epoch trace.")
            for detail in draw_review(data):
                lines.append(f"Session {index}, seat {seat}. {detail}")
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
                          f"expired or changed owner {outcome(2)}, interrupted by recovery {count('actions_interrupted')}, unresolved {count('actions_pending')}.",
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
                                                   'no_resources','duplicate_damage','incomplete_boot','stale_profile','unverified_clock','admission_timeout','script_error','empty_collection')):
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
