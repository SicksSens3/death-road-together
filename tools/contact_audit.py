"""Match local bench overlap candidates to native application and damage.
Run on a host anim_log CSV. No raw lines, machine identifiers or names are emitted.
"""
import collections
import json
import sys

def analyze(lines):
    by_key = collections.defaultdict(list)
    counts = collections.defaultdict(collections.Counter)
    ignored = 0
    for line in lines:
        if not line.startswith(('QAcontact,', 'QAdead,', 'QAapply,', 'QAswingGate,', 'QAobstacle,', 'D,')):
            continue
        tag, *fields = line.rstrip().split(',')
        if len(fields) != {'QAcontact': 12, 'QAdead': 12, 'QAapply': 10, 'QAswingGate': 11, 'QAobstacle': 12, 'D': 14}[tag]:
            raise ValueError('Incomplete contact trace')
        at, epoch, tick, room, seat, mode, source, serial, target, life, *tail = map(int, fields)
        if not serial or not life or not epoch or seat not in range(1, 5) or mode not in range(3):
            ignored += 1
            continue
        # Probes for a single action can repeat and a shot can last multiple ticks.
        # Match the exact source, action, room, seat and target incarnation.
        key = epoch, room, seat, mode, source, serial, target, life
        by_key[key].append((at, tag, tail))

    for key, rows in by_key.items():
        _, _, seat, mode, _, _, target, _ = key
        bucket = counts[f'P{seat}-' + ('swing', 'shot', 'area')[mode]]
        probes = [t for t, tag, _ in rows if tag == 'QAcontact']
        selected = [t for t, tag, v in rows if tag == 'QAcontact' and v[0] == target]
        apply = [t for t, tag, _ in rows if tag == 'QAapply']
        callbacks = [(t, v) for t, tag, v in rows if tag == 'D']
        bucket['overlap_records'] += len(probes)
        bucket['contact_targets'] += bool(probes)
        bucket['selected_targets'] += bool(selected)
        bucket['apply_targets'] += bool(apply)
        bucket['callbacks'] += len(callbacks)
        if probes and not selected and mode != 2:
            bucket['not_selected_at_query_end'] += 1
        if selected:
            application = min((t for t in apply if t >= min(selected)), default=None)
            if application is None:
                bucket['selected_without_later_apply'] += 1
                gates = {v[0] for t, tag, v in rows if tag == 'QAswingGate' and t >= min(selected)}
                if gates == {1}:
                    bucket['unapplied_with_obstacle'] += 1
                    samples = [v for t, tag, v in rows if tag == 'QAobstacle' and t >= min(selected)]
                    if samples and len(samples) == len(selected) and all(v == [0, 1] for v in samples):
                        bucket['nearer_obstacle_all_queries'] += 1
                    elif samples:
                        bucket['obstacle_inconclusive'] += 1
                elif gates == {0}:
                    bucket['unapplied_without_obstacle'] += 1
                elif gates:
                    bucket['unapplied_mixed_obstacle'] += 1
            elif any(t >= application for t, _ in callbacks):
                bucket['selected_with_callback'] += 1
            else:
                bucket['selected_apply_without_callback'] += 1
        if apply and not any(t >= min(apply) for t, _ in callbacks):
            bucket['apply_without_later_damage_call'] += 1
        if callbacks and not probes:
            # A contact with an already dead target never earns coverage
            # for a living one, even when the native code calls damage.
            dead = [t for t, tag, _ in rows if tag == 'QAdead']
            if dead and all(min(dead) <= t and v[1] <= 0 for t, v in callbacks):
                bucket['dead_probe_only'] += 1
            else:
                bucket['no_probe_evidence'] += 1
                if all(v[1] <= 0 for _, v in callbacks):
                    bucket['unprobed_dead'] += 1
                elif all(v[0] == 0 for _, v in callbacks):
                    bucket['unprobed_zero_request'] += 1
                else:
                    bucket['unprobed_live_request'] += 1
        positives = 0
        for _, (amount, old, new, valid) in callbacks:
            if amount == 0:
                bucket['zero_request'] += 1
            if not valid:
                bucket['unresolved_health'] += 1
            elif amount > 0 and old <= 0:
                bucket['already_dead'] += 1
            elif amount > 0:
                positives += 1
                bucket['positive_loss' if new < old else 'positive_without_loss'] += 1
        if positives > 1:
            bucket['repeat_positive_pairs'] += 1
    return {'unattributed_records': ignored, 'by_seat': dict(counts)}

if __name__ == '__main__':
    with open(sys.argv[1], encoding='ascii') as f:
        print(json.dumps(analyze(f), indent=2, sort_keys=True))
