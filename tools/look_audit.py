"""Match bench cosmetic inputs and death labels on a shared monotonic clock.

Each file is a single mission session. Pass host and one guest animation CSV,
then the guest's assigned player number (2..4), not its process number.
"""
from bisect import bisect_left
from collections import Counter, defaultdict
import json
import sys


def collect(rows, side, seat):
    looks, labels = defaultdict(list), defaultdict(list)
    for line in rows:
        if line.startswith('QAlook,'):
            a = line.strip().split(',')
            if len(a) != 26 or a[1] != side:
                raise ValueError('Unexpected cosmetic sample')
            t, epoch, room, actor, life, *values = map(int, a[2:])
            looks[epoch, room, actor, life].append((t, tuple(values)))
        elif line.startswith('E,') and ',trader-' in line:
            _, t, stage, actor, life, value = line.strip().split(',')
            seat_id, glyph = divmod(int(value), 256)
            if side == 'H' and (stage != 'trader-queue' or seat_id != seat):
                continue
            if side == 'G' and stage not in ('trader-receive', 'trader-draw'):
                continue
            labels[int(actor), int(life), 'trader'].append((int(t), stage, glyph))
        elif line.startswith('E,') and ',skull-' in line:
            _, t, stage, actor, life, value = line.strip().split(',')
            if side == 'H' and (stage != 'skull-queued' or int(value) != seat):
                continue
            if side == 'G' and stage not in ('skull-received', 'skull-drawn'):
                continue
            labels[int(actor), int(life), stage].append(int(t))
    return looks, labels


def trader_counts(queued, events, stats):
    # Native refreshes repeat the same label. Only transitions require a
    # new receipt. A clear must be received and never draws a visible icon.
    changes = []
    for at, _, glyph in sorted(queued):
        if not changes or glyph != changes[-1][1]:
            changes.append((at, glyph))
    received, drawn = [], []
    latest = None
    for at, stage, glyph in sorted(events, key=lambda e: e[0]):
        if stage == 'trader-receive':
            latest = glyph
            received.append((at, glyph))
        elif not latest or latest != glyph:
            stats['trader_stale_draws'] += 1
        else:
            drawn.append((at, glyph))
    # A trader may vanish after drawing the right icon once. Keep a separate
    # signal for repeated receipts without any intervening draw. Ignore the
    # final, possibly truncated interval and brief gaps during transitions.
    last_visible = last_receipt = None
    for at, stage, glyph in sorted(events, key=lambda e: e[0]):
        if stage == 'trader-receive':
            # Dialogue can suspend native refreshes. An interval without
            # host reports cannot establish that the guest missed a draw.
            suspended = last_receipt is None or at - last_receipt > 500000
            last_receipt = at
            if suspended or not glyph or last_visible is None or last_visible[1] != glyph:
                last_visible = (at, glyph)
            elif at - last_visible[0] >= 500000:
                stats['trader_long_gap_us'] = max(stats['trader_long_gap_us'], at - last_visible[0])
        elif last_visible and glyph == last_visible[1]:
            last_visible = (at, glyph)
    for i, (at, glyph) in enumerate(changes):
        end = min(at+2000000, changes[i+1][0]) if i+1 < len(changes) else at+2000000
        stats['trader_icons' if glyph else 'trader_clears'] += 1
        pos = bisect_left(received, (at,))
        while pos < len(received) and received[pos][0] < end and received[pos][1] != glyph:
            pos += 1
        if pos == len(received) or received[pos][0] >= end:
            stats['trader_no_receipt'] += 1
            continue
        if not glyph:
            continue
        j = bisect_left(drawn, (received[pos][0],))
        if j < len(drawn) and drawn[j][0] < end and drawn[j][1] == glyph:
            stats['trader_drawn'] += 1
        else:
            stats['trader_no_draw'] += 1


def compare(host, guest, seat):
    if seat not in (2, 3, 4):
        raise ValueError('Expected guest player number')
    h, sent = collect(host, 'H', seat)
    g, seen = collect(guest, 'G', seat)
    stats = Counter()
    for key, track in g.items():
        if key not in h:
            stats['unknown_actor_samples'] += len(track)
            continue
        source = sorted(h[key])
        times = [v[0] for v in source]
        for at, values in track:
            k = bisect_left(times, at)
            nearest, ref = min(source[max(0, k-1):k+1], key=lambda v: abs(v[0]-at))
            if abs(nearest-at) > 120000:
                stats['outside_window'] += 1
                continue
            stats['pairs'] += 1
            if values[:7] != ref[:7]:
                stats['parts_differ'] += 1
            if -1 in values[7:] or -1 in ref[7:]:
                stats['invalid_tint'] += 1
            elif values[7:] != ref[7:]:
                stats['tints_differ'] += 1
    # Require a queue, receipt and draw in order. Do not count a redraw or
    # use a repeated notification as evidence for another generation.
    for (actor, life, stage), times in sent.items():
        if stage == 'trader':
            trader_counts(times, seen[actor, life, 'trader'], stats)
            continue
        receipts = sorted(seen[actor, life, 'skull-received'])
        draws = sorted(seen[actor, life, 'skull-drawn'])
        times.sort()
        for j, t in enumerate(times):
            end = min(t+2000000, times[j+1]) if j+1 < len(times) else t+2000000
            stats['queued'] += 1
            at = bisect_left(receipts, t)
            if at >= len(receipts) or receipts[at] >= end:
                continue
            stats['received'] += 1
            pos = bisect_left(draws, receipts[at])
            if pos < len(draws) and draws[pos] < end:
                stats['drawn'] += 1
    return dict(stats)


if __name__ == '__main__':
    with open(sys.argv[1], encoding='ascii') as host, open(sys.argv[2], encoding='ascii') as guest:
        print(json.dumps(compare(host, guest, int(sys.argv[3])), indent=2))
