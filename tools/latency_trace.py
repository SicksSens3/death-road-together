"""Same-clock QA traces only. Run on an archived two_copies folder, optionally with a guest number."""
import argparse
import bisect
import collections
from pathlib import Path


def distribution(values):
    a = sorted(values)
    if not a:
        return {}
    return dict(n=len(a), median=round(a[(len(a)-1)//2], 2),
                p95=round(a[int(.95*(len(a)-1))], 2), peak=round(a[-1], 2))


def stages(folder, player=2):
    if player not in (2, 3, 4):
        raise ValueError("Expected a guest number from 2 through 4")
    # Connection order can differ from the window number, especially in a
    # four-player lobby. Only the locally owned survivor identifies this seat.
    # A spectator camera can follow several OTHER survivors after death.
    # New captures explicitly mark the input owner. Older captures start
    # with the controlled survivor. Never infer a new owner from a camera.
    owners = set()
    first = None
    with (Path(folder) / f'anim_log_p{player}.csv').open(encoding='ascii') as trace:
        for row in trace:
            if row.startswith('E,') and ',local-seat,' in row:
                owners.add(int(row.split(',')[3]))
            elif first is None and row.startswith('G,'):
                cols = row.split(',', 7)
                if cols[4] == '1' and cols[6] == '0':
                    first = int(cols[5])
    seat = next(iter(owners)) if len(owners)==1 else first if not owners else None
    if seat not in (1,2,3):
        seat = 1 if player == 2 and not (Path(folder)/'anim_log_p3.csv').exists() and not owners else None
    sent, received, sampled, first, inputs = {}, {}, {}, {}, collections.defaultdict(dict)
    counts = collections.Counter()
    host_z, guest_z = set(), set()
    source = {}
    preview_deltas = []
    cameras, arrivals, selections = [], {}, []
    accepted_events, visible_events = {}, set()
    preview_actions, live_actions = set(), set()
    first_part, expected, masks = {}, {}, collections.defaultdict(int)
    spans, transient, drawn = {}, {}, set()
    fresh_wait, transient_wait, facing, repeats = [], [], [], 0
    ambiguous = set()
    corrections, cue_times, ack_times, blends, buffers, ages = [], [], [], [], [], []
    residuals = []
    launches, first_cues, resolved = {}, set(), set()
    eligible, presented, live_press = set(), set(), {}
    press_age = []
    outcomes = collections.Counter()
    action_press = {}
    interrupted = set()
    for side in (1, player):
        path = Path(folder) / f'anim_log_p{side}.csv'
        with path.open(encoding='ascii') as trace:
            for line in trace:
                if side != 1 and line.startswith('C,G,'):
                    c = line.strip().split(',')
                    if len(c) >= 11:
                        cameras.append((int(c[2]), c[3], c[4], int(c[10])))
                    continue
                if side != 1 and line.startswith('W,'):
                    _, ep, rm, seq, tick, event, kind = line.strip().split(',')
                    accepted_events[(ep, rm, seq), event] = int(kind)
                    continue
                if line[:2] not in ('X,', 'F,', 'Z,', 'E,', 'Y,'):
                    continue
                if line.startswith('E,'):
                    if side != 1:
                        _, stamp, name, a, b, c = line.strip().split(',')
                        if name == 'own-reconcile':
                            corrections.append(int(a)/100)
                        elif name == 'local-cue':
                            # Legacy traces have only an eight-bit sequence and age.
                            number = live_press.get(a)
                            if number in eligible and number not in presented:
                                delay = int(stamp)-launches[number]
                                if 0 <= delay < 100000:
                                    press_age.append(delay/1000)
                                    presented.add(number)
                            if a not in first_cues:
                                cue_times.append(int(c))
                                first_cues.add(a)
                        elif name == 'press-state':
                            first_cues.discard(a)
                        elif name == 'action-open':
                            launches[a] = int(stamp)
                            action_press[a] = b
                            live_press[b] = a
                            if int(c):
                                eligible.add(a)
                            first_cues.discard(b)
                        elif name == 'action-interrupted' and a in launches and a not in resolved:
                            # The returning connection may reuse an eight-bit
                            # press. Only the original action number and press
                            # can identify feedback discarded on reset.
                            if action_press[a] == b and int(stamp) >= launches[a]:
                                interrupted.add(a)
                                resolved.add(a)
                        elif name == 'action-close' and a in launches and a not in resolved:
                            dt = int(stamp)-launches[a]
                            # Closing an expired action requires a fresh host observation.
                            # A modal vote can defer this well beyond the normal ack window.
                            if (action_press[a] == c and dt >= 0 and
                                    (b == '2' or (b in ('0', '1') and dt <= 3000000))):
                                resolved.add(a)
                                outcomes[b] += 1
                                if b in ('0','1'):
                                    ack_times.append(dt/1000)
                        elif name == 'view-correction':
                            blends.append(int(a)/100)
                            if int(c) > 0:
                                residuals.append((int(c)-1)/100)
                        elif name == 'playout':
                            buffers.append(int(b))
                        elif name == 'presentation-age' and int(a) >= 0:
                            ages.append(int(a)/1000)
                    if ',fx-rescue,' in line:
                        counts['rescued_sprites'] += int(line.split(',')[4])
                        continue
                    if ',fx-early,' in line:
                        _, t, _, seq, added, lag = line.strip().split(',')
                        counts['early_sprites'] += int(added)
                        transient[seq] = int(t)
                        continue
                    if ',press-facing,' in line:
                        facing.append(int(line.strip().split(',')[-1]))
                        continue
                    if ',input-' not in line:
                        continue
                    _, t, action, ep, seq, value = line.strip().split(',')
                    if side == 1 and int(value) != seat:
                        continue
                    if action in ('input-send', 'input-apply', 'input-arrive', 'input-render', 'input-echo', 'input-submitted', 'input-sample'):
                        if action == 'input-send' and 'send' in inputs[ep, seq]:
                            ambiguous.add((ep, seq))  # Reconnected, counter restarted
                        inputs[ep, seq].setdefault(action[6:], int(t))
                    continue
                if line.startswith('Z,'):
                    _, role, t, ep, room, actor, gen, serial, tick, start, value, preview, visit = line.strip().split(',')
                    if int(serial) and int(value):
                        key = (ep, room, actor, gen, serial)
                        (host_z if role == 'H' else guest_z).add(key)
                        # Raw position is a snapshot in a preview. Match its
                        # actual source rather than fitting the live room lag.
                        if role == 'G':
                            (preview_actions if int(preview) else live_actions).add(key)
                        if role == 'H':
                            source[key, tick, start] = int(value)
                        elif int(preview):
                            raw = source.get((key, tick, start))
                            if raw is None:
                                counts['unmatched_preview'] += 1
                            else:
                                preview_deltas.append(abs(raw-int(value)))
                        counts['z_preview_rows' if int(preview) else 'z_live_rows' if role == 'G' else 'z_host_rows'] += 1
                    continue
                if line.startswith('X,'):
                    _, role, t, ep, room, seq, tick, part, total, size, status = line.strip().split(',')
                    t = int(t)
                    key = (ep, room, seq)
                    if role == 'H' and int(status) == seat:
                        sent[key, part] = t
                    elif role == 'G':
                        if int(status) == 1:
                            received[key, part] = t
                            arrivals.setdefault(key, t)
                            if int(size):
                                spans.setdefault(key, t)
                                first_part.setdefault(key, part)
                                expected[key] = (1 << int(total)) - 1
                                masks[key] |= 1 << int(part)
                        else:
                            counts['other_room' if int(status) < 0 else 'rejected'] += 1
                    elif role == 'P':
                        sampled.setdefault(key, t)
                        selections.append((t, key))
                    continue
                if side != 1 and line.startswith('Y,'):
                    _, t, ep, room, seq, event, kind = line.strip().split(',')
                    key = (ep, room, seq)
                    if (key, event) in drawn:
                        repeats += 1
                    elif key in spans and int(kind) in (1, 3, 4, 6):
                        elapsed = (int(t)-spans[key])/1000
                        transient_wait.append(elapsed)
                        if seq in transient and 0 <= int(t)-transient[seq] <= 12000 and key not in sampled:
                            fresh_wait.append(elapsed)
                    drawn.add((key, event))
                    visible_events.add((ep, room, event))
                    continue
                if side != 1 and line.startswith('F,G,'):
                    a = line.strip().split(',')
                    key = (a[3], a[4], a[17])
                    if key not in first:
                        first[key] = int(a[2])
                    counts['draws'] += 1
    for key in ambiguous:
        del inputs[key]
    out = dict(counts, seat=seat, seat_source="explicit" if owners and seat else "initial" if seat else "unknown", preview_delta_ticks=distribution(preview_deltas))
    out.update(reused_inputs=len(ambiguous), repeat_draws=repeats,
               transient_wait=distribution(transient_wait), early_wait=distribution(fresh_wait),
               local_facing=distribution(facing))
    out.update(sent=len(sent), accepted=len(received), drawn_sequences=len(first),
               host_actions=len(host_z), guest_actions=len(guest_z), unknown_actions=len(guest_z-host_z),
               accepted_nonempty=len(spans), never_drawn=len(spans.keys()-first.keys()),
               never_sampled=len(spans.keys()-sampled.keys()), unmatched=len(first.keys()-spans.keys()))
    complete = {key for key in spans if masks[key] == expected[key]}
    out.update(assembled=len(complete), incomplete=len(spans)-len(complete),
               assembled_undrawn=len(complete-first.keys()),
               preview_live_actions=len(preview_actions & live_actions))
    # Disjoint observations about undrawn sequences, not proof of loss.
    # Use only the next camera record in a short window, never a later visit.
    cameras.sort()
    bursts = {a for a, b in zip(arrivals, list(arrivals)[1:])
              if a[:2] == b[:2] and 0 <= arrivals[b]-arrivals[a] < 1000}
    missing = spans.keys()-first.keys()
    away = set()
    for k in missing:
        i = bisect.bisect_left(cameras, (spans[k],))
        if i < len(cameras):
            at, ep, rm, preview = cameras[i]
            if at-spans[k] <= 50000 and preview and ep == k[0] and rm != k[1]:
                away.add(k)
    out.update(undrawn_other_preview=len(away),
               undrawn_burst=len((missing-away) & bursts),
               undrawn_unclassified=len(missing-away-bursts))
    # A packet may arrive before the camera changes but still be waiting
    # for playout when the door opens. Look past the first camera sample.
    # Preserve the original count above to compare with older reports.
    transition, replaced, age_out = set(), set(), set()
    selections.sort()
    for k in missing-away:
        t = spans[k]
        i = bisect.bisect_left(cameras, (t,))
        j = bisect.bisect_left(selections, (t,))
        next_room = next((at for at, ep, rm, _ in cameras[i:i+6]
                          if at-t <= 40000 and (ep, rm) != k[:2]), None)
        newer = next((at for at, key in selections[j:j+8] if at-t <= 50000
                      and key[:2] == k[:2] and 0 < (int(key[2])-int(k[2])) % 65536 < 32768), None)
        if next_room is not None and (newer is None or next_room <= newer):
            transition.add(k)
        elif newer is not None:
            replaced.add(k)
        elif i < len(cameras) and cameras[-1][0] > t+40000 and k not in sampled:
            age_out.add(k)
    remaining = missing-away-bursts-transition-replaced-age_out
    cut_off = {k for k in remaining if cameras and cameras[-1][0]-spans[k] <= 40000
               and k not in sampled}
    out.update(undrawn_trace_end=len(cut_off),
               undrawn_transition=len(transition-bursts), undrawn_newer_selection=len(replaced-bursts),
               undrawn_unselected_past_40ms=len(age_out-bursts),
               undrawn_unknown=len(remaining-cut_off))
    # Sequence numbers identify refreshes. Event numbers identify individual
    # sprites. A draw in another room or epoch cannot satisfy an event.
    if accepted_events:
        events = collections.defaultdict(set)
        short = set()
        smoke = set()
        for (key, event), kind in accepted_events.items():
            identity = (*key[:2], event)
            events[identity].add(key)
            if kind in (1, 3, 4, 6):
                short.add(identity)
            elif kind == 5:
                smoke.add(identity)
        unseen = events.keys()-visible_events
        hidden = {e for e in unseen if events[e] <= (away | transition)}
        # A test can stop mid-burst, before the next draw. Preserve the
        # gross "other" count while identifying truncated observations.
        truncated = {event for event in ((unseen-hidden) & short) if cameras and
                     all(k in spans and k not in sampled and cameras[-1][0]-spans[k] <= 40000
                         for k in events[event])}
        # A shutdown can cut off moving effects too. Report only identities
        # with every receipt strictly after the final selection. This is
        # timing evidence, never credit for a successful draw.
        after_last = sum(bool(selections) and all(
            k in spans and spans[k] > selections[-1][0] for k in events[e])
            for e in unseen)
        out.update(unseen_short_at_end=len(truncated),
                   unseen_after_last_selection=after_last,
                   sprite_events=len(events), unseen_events=len(unseen),
                   smoke_events=len(smoke), unseen_smoke=len(unseen & smoke),
                   unseen_smoke_burst=sum(events[e] <= bursts for e in unseen & smoke),
                   unseen_only_at_door=len(hidden), short_events=len(short),
                   unseen_short=len(unseen & short), unseen_short_away=len(hidden & short),
                   unseen_short_other=len((unseen-hidden) & short))
    # Compare both intervals for the same drawn sequences. All accepted
    # parts include superseded updates and have a different distribution.
    paired = [(spans[k]-sent[k, first_part[k]], t-spans[k])
              for k, t in first.items() if k in first_part and (k, first_part[k]) in sent]
    out.update(drawn_send_receive=distribution(a/1000 for a, b in paired),
               drawn_receive_draw=distribution(b/1000 for a, b in paired),
               drawn_over_200_before_receive=sum(a > 200000 for a, b in paired))

    def delta(start, end):
        return distribution((t-start[k])/1000 for k, t in end.items() if k in start)
    out['early_to_regular_selection'] = distribution((sampled[k]-v)/1000 for k,v in first.items() if k in sampled and sampled[k]>v)
    out['send_receive'] = delta(sent, received)
    out['receive_select'] = delta(spans, sampled)
    out['receive_draw'] = delta(spans, first)
    for a, b in [('sample', 'render'), ('send', 'render'), ('send', 'submitted'), ('send', 'arrive'), ('arrive', 'apply'), ('apply', 'echo'), ('send', 'echo')]:
        out[a+'_'+b] = distribution((x[b]-x[a])/1000 for x in inputs.values() if a in x and b in x and x[b] >= x[a])
    out.update(reconcile_px=distribution(corrections), first_cue_ms=distribution(press_age if launches else cue_times),
               eligible_cues=len(eligible), presented_cues=len(presented),
               action_ack_ms=distribution(ack_times), actions_opened=len(launches),
               actions_pending=len(launches)-len(resolved), actions_interrupted=len(interrupted),
               action_outcomes=dict(outcomes),
               blend_px_s=distribution(blends), residual_px=distribution(residuals), buffer_ms=distribution(buffers),
               scene_age_ms=distribution(ages))
    return out


def pose_pair(track, tick, old, new, totals):
    """Compare a live draw with the host tick used to interpolate its feet."""
    i = bisect.bisect_left(track.tick, tick)
    if i == len(track.tick) or track.tick[i] != tick or (
            i+1 < len(track.tick) and track.tick[i+1] == tick):
        totals['missing_tick'] += 1
        if i < len(track.tick) and track.tick[i] == tick:
            cause = 'duplicate_tick'
        elif i == 0:
            cause = 'before_track'
        elif i == len(track.tick):
            cause = 'after_track'
        else:
            cause = 'tick_gap'
        totals[cause] += 1
        totals['missing_active_draw'] += int(new > 0)
        return None
    ref = int(track.f['attack22c'][i])
    if new != ref:
        totals['draw_mismatch'] += 1
        # A countdown can jump from 31 to 60 when an attack restarts.
        # Compare distinct adjacent ticks, never infer delay from subtraction.
        if (i and track.tick[i-1] == tick-1 and (i < 2 or track.tick[i-2] != tick-1)
                and int(track.f['attack22c'][i-1]) == new):
            totals['matches_previous_tick'] += 1
    if not ref:
        totals['idle'] += 1
        totals['idle_before'] += int(old != 0)
        totals['idle_after'] += int(new != 0)
        return i
    totals['samples'] += 1
    totals['before'] += int(old > 0 and abs(old-ref) <= 1)
    totals['after'] += int(new > 0 and abs(new-ref) <= 1)
    totals['exact_before'] += int(old == ref)
    totals['exact_after'] += int(new == ref)
    return i


def fit_observation(group, h, fitted, sampled, old, new):
    # Delay fitting describes a whole track. The actual sampled tick can
    # differ on a particular frame, especially during a pause or a turn.
    ref = int(h.f['attack22c'][fitted])
    before = old > 0 and abs(old-ref) <= 1
    after = new > 0 and abs(new-ref) <= 1
    group['samples'] += 1
    group['before'] += int(before)
    group['after'] += int(after)
    group['lost'] += int(before and not after)
    group['gained'] += int(after and not before)
    if before and not after:
        if sampled is None:
            group['lost_unverified'] += 1
        elif int(h.f['attack22c'][sampled]) != new:
            group['lost_mismatch'] += 1
        else:
            group['lost_exact_pose'] += 1
    if sampled is None:
        group['no_reference'] += 1
    elif sampled != fitted:
        group['different_tick'] += 1
        if not after and int(h.f['attack22c'][sampled]) == new:
            group['fit_miss_exact_pose'] += 1


def paired_attacks(folder, player=2):
    """Compare baseline and body-aware countdowns on identical live draws."""
    if __package__:
        from . import anim_compare as tracks
    else:
        import anim_compare as tracks
    folder = Path(folder)
    guest_path = folder / f'anim_log_p{player}.csv'
    host, _, _, _ = tracks.load(folder / 'anim_log_p1.csv', 'H')
    views = collections.Counter()
    guest, _, cameras, _ = tracks.load(guest_path, 'G', view_states=views)
    common, _ = tracks.global_offset(host, guest)
    # A stationary scene may have no fit at all. The marker still names
    # the precise host tick and needs no position or clock estimate.
    baseline, poses = {}, {}
    marker = pose = None
    with guest_path.open(encoding='ascii') as trace:
        for line in trace:
            if line.startswith('E,') and ',z-tick,' in line:
                pose = tuple(map(int, line.split(',')[3:6]))
            elif line.startswith('E,') and ',z-body,' in line:
                marker = tuple(map(int, line.split(',')[3:6]))
            elif (marker or pose) and line.startswith('G,'):
                row = line.split(',')
                if row[4] == '2' and row[6] != '3':
                    if pose:
                        actor, tick, generation = pose
                        if int(row[3]) != actor or int(row[42]) != generation:
                            raise ValueError('Zombie pose marker mismatch')
                        poses[int(row[1]), actor] = tick
                        pose = None
                    if marker is None:
                        continue
                    actor, old, new = marker
                    if int(row[3]) != actor or int(row[26]) != new:
                        raise ValueError("Zombie timing row does not match the draw")
                    baseline[int(row[1]), actor] = old
                    marker = None
    # A host trace can end before the guest. Separate those unavailable
    # references from a hole in an otherwise recorded actor timeline.
    host_end = {}
    for (identity, _), track in host.items():
        host_end[identity[0]] = max(host_end.get(identity[0], -1), track.tick[-1])
    starts, last = [], None
    for c in cameras:
        current = (c['epoch'], c['room'], c['preview'])
        if current != last and not c['preview']:
            starts.append(c['t'])
        last = current
    groups = collections.defaultdict(collections.Counter)
    ages = collections.defaultdict(list)
    for (identity, owned), g in guest.items():
        h = host.get((identity, False))
        if owned or g.kind != 2:
            continue
        groups['pose']['guest_draws'] += len(g.t)
        if h is None:
            groups['pose']['no_host_track'] += len(g.t)
            groups['pose']['orphan_active_draw'] += sum(v > 0 for v in g.f['attack22c'])
            continue
        delay, err = tracks.actor_offset(h, g, common) if common is not None else (None, None)
        speed = tracks.speeds(g)
        last_turn = float('-inf')
        for i, t in enumerate(g.t):
            if i and g.f['facing'][i] != g.f['facing'][i-1]:
                last_turn = t
            motion = ('turn' if t-last_turn < 100 else
                      'moving' if speed[i] >= tracks.MOVING_PX_S else 'still')
            new = int(g.f['attack22c'][i])
            key = (round(t*1000), identity[2])
            old = baseline.get(key, 0)
            sampled = None
            if key in poses:
                sampled = pose_pair(h, poses[key], old, new, groups['pose'])
                if sampled is None and poses[key] > host_end[identity[0]]:
                    groups['pose']['past_host_epoch_trace'] += 1
                    groups['pose']['active_past_host_epoch_trace'] += int(new > 0)
                if sampled is not None and h.f['attack22c'][sampled]:
                    # Shared local clock, through guest draw submission only.
                    age = t - h.t[sampled]
                    ages['all'].append(age)
                    ages[motion].append(age)
                    cam = tracks.camera_at(cameras, t)
                    if cam and (cam['epoch'], cam['room']) == identity[:2] and tracks.in_view(cam, g.x[i], g.y[i]):
                        ages['in_view'].append(age)
            else:
                groups['pose']['no_marker'] += 1
                groups['pose']['unmarked_active_draw'] += int(new > 0)
            if delay is None or (not baseline and not poses):
                continue
            start = bisect.bisect_right(starts, t)-1
            early = start >= 0 and t-starts[start] < 150
            for label, lag in [('actor', delay), ('common', common)]:
                j = tracks.at(h, t-lag)
                if j is None or t-lag-h.t[j] > 75:
                    continue
                ref = int(h.f['attack22c'][j])
                if not ref:
                    continue
                if label == 'actor':
                    fit_observation(groups['fit_' + motion], h, j, sampled, old, new)
                    if err is None:
                        fit_observation(groups['fit_fallback'], h, j, sampled, old, new)
                for key in (label, label+('_entry' if early else '_later')):
                    group = groups[key]
                    group['samples'] += 1
                    group['before'] += int(old > 0 and abs(old-ref) <= 1)
                    group['after'] += int(new > 0 and abs(new-ref) <= 1)
                    group['exact_before'] += int(old == ref)
                    group['exact_after'] += int(new == ref)
    result = {k: dict(v) for k, v in groups.items()}
    if views:
        result['view_states'] = dict(views)
    if ages:
        result['pose_age_ms'] = {k: distribution(v) for k, v in ages.items()}
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('player', type=int, nargs='?', default=2)
    parser.add_argument('--paired', action='store_true', help='Compare both zombie playback clocks')
    parser.add_argument('--live', action='store_true', help='Summarize a single Steam guest timing capture')
    args = parser.parse_args()
    if args.live:
        if args.paired:
            parser.error('--paired requires bench captures')
        from session_monitor import Monitor
        import json
        stats = Monitor(args.folder, live=True).read()
        if not stats.get('input_echoes') or not stats.get('playout_intervals'):
            parser.error('No guest gameplay samples. Check the folder and play on foot as a guest.')
        print(json.dumps(stats, sort_keys=True, indent=2))
        raise SystemExit(0)
    for key, value in stages(args.folder, args.player).items():
        print(key, value)
    if args.paired:
        print('attack_pairs', paired_attacks(args.folder, args.player))
