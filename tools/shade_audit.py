"""Compare host and guest QAshade CSV rows captured on one Windows clock."""
from bisect import bisect_left
from collections import defaultdict
import json
from math import hypot, isfinite
import sys


def samples(stream, side, start, stop):
    tracks = defaultdict(list)
    for line in stream:
        if not line.startswith('QAshade,'):
            continue
        row = line.strip().split(',')
        if len(row) != 28 or row[1] not in side:
            raise ValueError('Unexpected shading trace format or seat')
        time = int(row[2])
        if not start <= time < stop:
            continue
        epoch, room, actor, generation, sprite = map(int, row[3:8])
        pos = tuple(map(float, row[8:12]))
        colours = tuple(map(int, row[12:]))
        if not all(map(isfinite, pos)) or any(v < 0 or v > 255 for v in colours):
            raise ValueError('Invalid vertex data')
        key = (row[1] in ('S', 'T'), epoch, room, actor, generation, sprite)
        tracks[key].append((time, pos, colours))
    for track in tracks.values():
        track.sort()
    return tracks


def compare(host, guest, start=0, stop=2**63):
    # Rate-limited observers sample every 250 ms. Nearest in time alone
    # is insufficient when an item moves or the players look elsewhere.
    h = samples(host, 'HS', start, stop)
    g = samples(guest, 'GT', start, stop)
    groups = defaultdict(list)
    for key in h.keys() & g.keys():
        shadow, epoch, room, actor, generation, sprite = key
        seen = set()
        times = [entry[0] for entry in h[key]]
        for time, pos, rgba in g[key]:
            after = bisect_left(times, time)
            j = min((i for i in (after-1, after) if 0 <= i < len(times)),
                    key=lambda i: abs(times[i]-time))
            t, ref, values = h[key][j]
            if j in seen or abs(time-t) > 180000 or hypot(pos[0]-ref[0], pos[1]-ref[1]) > .55:
                continue
            seen.add(j)
            delta = hypot(pos[2]-ref[2], pos[3]-ref[3])
            band = 'aligned' if delta <= 1.1 else 'near' if delta <= 5 else 'offset'
            section = 'shadow' if shadow else 'colour'
            rgb = sum(abs(a-b) for i, (a, b) in enumerate(zip(rgba, values)) if i % 4 != 3)/12
            groups[section+'_'+band].append((rgb, key, rgba == values))

    result = {}
    for group, rows in sorted(groups.items()):
        values = sorted(r[0] for r in rows)
        result[group] = dict(pairs=len(rows), objects=len({r[1] for r in rows}),
                             exact_rgba=sum(r[2] for r in rows),
                             rgb_mae=round(sum(values)/len(values), 3),
                             p95=round(values[(len(values)*95-1)//100], 3),
                             peak=round(values[-1], 3), peak_sprite=max(rows)[1][-1])
    return result


if __name__ == '__main__':
    with open(sys.argv[1], encoding='ascii') as host, open(sys.argv[2], encoding='ascii') as guest:
        print(json.dumps(compare(host, guest, *map(int, sys.argv[3:])), indent=2))
