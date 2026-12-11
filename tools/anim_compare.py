#!/usr/bin/env python3
"""Compare how things animate on the host with how the guest draws them (tests only).

Both copies run with DRTC_TEST_ANIM_LOG=1 and write anim_log.csv beside online.log (src/online/anim_log.h):
the host one row per thing per native tick, the guest one row per drawn thing per frame, same fields.

    python tools/anim_compare.py <host anim_log.csv> <guest anim_log.csv> [--json out.json] [--label name]

The two files are lined up by where each body is: for every remote actor, the guest draws the host's
position some time later (network delay plus the guest's playout delay). The tool finds that delay per actor
by matching positions, so it works across two PCs whose clocks differ. Every animation number below is then
measured against the actor's own body: an attack the guest starts 0 ms "after the body" starts exactly when
the drawn body is where the host's attack happened; negative means the animation runs ahead of the body.

Standard library only. Reports, per kind (1 player, 2 zombie, 4 resident or pet):
  body lag         how far behind the host each drawn body is (ms)
  field match      share of guest frames whose field equals the host's at the body's time
  missed states    host value runs (by length) the guest never drew near their time
  walk rate        leg-frame changes per second while moving, guest / host
  frozen legs      moving actors whose drawn leg frame stays put > 300 ms while the host's changes
  one-shots        attacks, hit flashes and falls: drawn or not, start vs body, frames drawn, held poses, and the
                   attack's direction error (0x164, which the native swing and zombie arm read)
  own survivor     stick/button change to the first drawn frame that reacts
  render coverage  actual submitted pet layers, selected prop sprites, and equipped weapon sprite sets

Pass --expect-pet-cycle, --expect-item-cycle, or --expect-weapon ID to fail when a
fixture misses its changing sprites. These checks compare sampled sets. They do not
assert frame-exact timing. The per-field report measures alignment on shared tracks.
"""
import argparse, bisect, csv, json, math, statistics, sys
from collections import Counter, defaultdict

FIELDS = ["facing", "tilt44", "step152", "turn153", "face154", "arm158", "aim15c", "aim164", "flash190",
          "ranged200", "w202", "engine208", "frame20a", "sw218", "sw21c", "sw220", "sw224", "attack22c",
          "wobble234", "top238", "flop239", "state23a", "mouth23d", "hp254", "tired278", "talk27f", "phase7c", "glow70"]
KIND = {1: "player", 2: "zombie", 4: "resident/pet"}
# Fields compared frame by frame, per kind: what the native draw for that kind reads and the guest sets.
COMPARE = {
    1: ["facing", "step152", "turn153", "state23a", "top238", "arm158", "aim15c", "aim164"],
    2: ["facing", "step152", "turn153", "flop239", "state23a", "tilt44", "attack22c", "flash190"],
    4: ["facing", "step152", "turn153", "state23a", "face154", "tired278", "talk27f"],
}
ANGLES = {"arm158", "aim15c", "aim164"}
DISCRETE = {"facing", "step152", "turn153", "flop239", "state23a", "top238", "face154", "tired278", "talk27f"}
MOVING_PX_S = 12.0      # faster than this counts as moving
FROZEN_MS = 300.0


class Track:
    __slots__ = ("t", "x", "y", "f", "kind", "seat", "src")

    def __init__(self):
        self.t, self.x, self.y, self.f = [], [], [], defaultdict(list)
        self.kind = self.seat = self.src = None


def load(path, side):
    tracks, events = defaultdict(Track), []
    with open(path, newline="") as fh:
        r = csv.reader(fh)
        head = next(r)
        col = {n: i for i, n in enumerate(head)}
        for row in r:
            if not row:
                continue
            if row[0] == "E":
                events.append((int(row[1]) / 1000.0, row[2], [int(v) for v in row[3:6]]))
                continue
            if row[0] != side or len(row) != len(head):
                continue
            src = int(row[col["src"]])
            if side == "G" and src == 3:
                continue  # previews of another room are not the live view
            # Older logs have no generation or room. Keep their original ID-based comparison.
            identity = tuple(int(row[col[n]]) for n in ("epoch", "room", "id", "generation", "kind", "pet_bank") if n in col)
            key = (identity, side == "G" and src == 0)
            tr = tracks[key]
            tr.kind, tr.seat, tr.src = int(row[col["kind"]]), int(row[col["seat"]]), src
            tr.t.append(int(row[col["t_us"]]) / 1000.0)
            tr.x.append(float(row[col["x"]]))
            tr.y.append(float(row[col["y"]]))
            for n in FIELDS + [n for n in ("weapon", "weapon_sprite") if n in col]:
                tr.f[n].append(float(row[col[n]]))
    return tracks, events


def at(tr, t):
    """Index of the sample in force at time t (the last one at or before t), or None."""
    i = bisect.bisect_right(tr.t, t) - 1
    return i if i >= 0 else None


def pos(tr, t):
    i = bisect.bisect_right(tr.t, t)
    if i <= 0 or i >= len(tr.t):
        return None
    a, b = i - 1, i
    span = tr.t[b] - tr.t[a]
    k = 0.0 if span <= 0 else (t - tr.t[a]) / span
    return tr.x[a] + (tr.x[b] - tr.x[a]) * k, tr.y[a] + (tr.y[b] - tr.y[a]) * k


def speeds(tr, window=100.0):
    """Speed in px/s at each sample, over the last ~window ms."""
    out, j = [], 0
    for i, t in enumerate(tr.t):
        while j < i and tr.t[i] - tr.t[j + 1] >= window:
            j += 1
        dt = tr.t[i] - tr.t[j]
        out.append(math.hypot(tr.x[i] - tr.x[j], tr.y[i] - tr.y[j]) / (dt / 1000.0) if dt > 0 else 0.0)
    return out


def motion_starts(tr, still_ms=300.0):
    sp, starts, still_since = speeds(tr), [], None
    for t, s in zip(tr.t, sp):
        if s < MOVING_PX_S:
            if still_since is None:
                still_since = t
        else:
            if still_since is not None and t - still_since >= still_ms:
                starts.append(t)
            still_since = None
    return starts


def fit_error(ht, gt, off, sample):
    errs = []
    for i in sample:
        p = pos(ht, gt.t[i] - off)
        if p:
            errs.append(math.hypot(p[0] - gt.x[i], p[1] - gt.y[i]))
    return statistics.median(errs) if len(errs) >= 10 else math.inf


def moving_sample(gt, limit=400):
    sp = speeds(gt)
    idx = [i for i, s in enumerate(sp) if s >= MOVING_PX_S]
    step = max(1, len(idx) // limit)
    return idx[::step]


def best_offset(pairs, lo, hi, step):
    best = (math.inf, None)
    off = lo
    while off <= hi:
        e = statistics.median([fit_error(h, g, off, s) for h, g, s in pairs] or [math.inf])
        if e < best[0]:
            best = (e, off)
        off += step
    return best


def global_offset(host, guest):
    """Guest clock minus host clock plus the typical body delay (ms)."""
    pairs = []
    for (aid, own), g in guest.items():
        h = host.get((aid, False))
        if own or not h or g.src not in (1, 2):
            continue
        s = moving_sample(g, 120)
        if len(s) >= 20:
            pairs.append((h, g, s))
    pairs.sort(key=lambda p: -len(p[2]))
    pairs = pairs[:12]
    if not pairs:
        return None, math.inf
    h0, h1 = min(t.t[0] for t in host.values()), max(t.t[-1] for t in host.values())
    g0, g1 = min(t.t[0] for t in guest.values()), max(t.t[-1] for t in guest.values())
    if g0 < h1 and h0 < g1:  # same clock (one PC): the delay is between 0 and 1.5 s
        lo, hi = -100.0, 1500.0
    else:  # two PCs: pair motion starts of the same actors to find the clock difference first
        diffs = []
        for h, g, _ in pairs:
            hs, gs = motion_starts(h), motion_starts(g)
            diffs += [b - a for a in hs for b in gs]
        if not diffs:
            return None, math.inf
        bins = defaultdict(int)
        for d in diffs:
            bins[round(d / 25.0)] += 1
        centre = max(bins.items(), key=lambda kv: kv[1])[0] * 25.0
        lo, hi = centre - 300.0, centre + 300.0
    err, off = best_offset(pairs, lo, hi, 10.0)
    if off is None:
        return None, math.inf
    err, off = best_offset(pairs, off - 12.0, off + 12.0, 1.0)
    return off, err


def actor_offset(h, g, base):
    s = moving_sample(g)
    if len(s) < 30:
        return base, None
    err, off = best_offset([(h, g, s)], base - 150.0, base + 150.0, 4.0)
    if off is None:
        return base, None
    err, off = best_offset([(h, g, s)], off - 4.0, off + 4.0, 1.0)
    return off, err


def angle_diff(a, b):
    d = (a - b + 180.0) % 360.0 - 180.0
    return abs(d)


def runs(tr, name, t0=None, t1=None):
    """(start, end, value) runs of one field."""
    out, vals = [], tr.f[name]
    start = None
    for i, t in enumerate(tr.t):
        if t0 is not None and (t < t0 or t > t1):
            continue
        if start is None:
            start, v = t, vals[i]
        elif vals[i] != v:
            out.append((start, t, v))
            start, v = t, vals[i]
    if start is not None:
        out.append((start, tr.t[-1], v))
    return out


def one_shots(tr, kind):
    """Host or guest starts of attacks, hit flashes and falls: (name, t, index)."""
    out = []
    f = tr.f
    for i in range(1, len(tr.t)):
        if f["attack22c"][i] > 0 and f["attack22c"][i - 1] <= 0:
            out.append(("attack", tr.t[i], i))
        elif kind == 1 and (f["sw218"][i] or f["sw21c"][i]) and not (f["sw218"][i - 1] or f["sw21c"][i - 1]) \
                and f["attack22c"][i] <= 0:
            out.append(("attack", tr.t[i], i))  # the guest draws a swing without the countdown
        if f["flash190"][i] > 0 and f["flash190"][i - 1] <= 0:
            out.append(("hit_flash", tr.t[i], i))
        # Zombies sway a few degrees while they walk; a fall is the tilt passing 45 degrees.
        if abs(f["tilt44"][i]) >= FALL_DEG and abs(f["tilt44"][i - 1]) < FALL_DEG:
            out.append(("fall", tr.t[i] if i < 2 else fall_start(tr, i), i))
    return out


FALL_DEG = 45.0


def fall_start(tr, i):
    """Back from the 45-degree crossing to where the tilt left the walking sway (|tilt| < 8)."""
    j = i
    while j > 0 and abs(tr.f["tilt44"][j - 1]) >= 8.0 and tr.t[i] - tr.t[j - 1] < 1000:
        j -= 1
    return tr.t[j]


def shot_extent(tr, name, i, host=False):
    """Frames of one one-shot from index i: (end time, distinct poses, held). The host's attack lasts while
    its countdown 0x22c runs; the guest's while it draws a countdown or a swing pose."""
    def on(j):
        f = tr.f
        if name == "attack":
            if f["attack22c"][i] > 0:  # a guest that plays the game's swing writes the countdown too
                return f["attack22c"][j] > 0
            return not host and bool(f["sw218"][j] or f["sw21c"][j])
        if name == "hit_flash":
            return f["flash190"][j] > 0
        return abs(f["tilt44"][j]) >= 8.0 and abs(f["tilt44"][j]) < 89.5
    poses, j = set(), i
    while j < len(tr.t) and on(j) and tr.t[j] - tr.t[i] < 2000:
        f = tr.f
        poses.add((f["sw218"][j], f["sw21c"][j], f["sw220"][j], f["sw224"][j], f["attack22c"][j],
                   f["flash190"][j], round(f["tilt44"][j], 1)))
        j += 1
    end = tr.t[min(j, len(tr.t) - 1)]
    return end, len(poses), len(poses) <= 1 and j - i >= 3


def pct(n, d):
    return round(100.0 * n / d, 1) if d else None


def compare(host, guest, events):
    rep = {"body_lag_ms": {}, "fields": {}, "missed": {}, "walk": {}, "frozen": {}, "one_shots": {}, "own": {}}
    off, err = global_offset(host, guest)
    h0, h1 = min(t.t[0] for t in host.values()), max(t.t[-1] for t in host.values())
    g0, g1 = min(t.t[0] for t in guest.values()), max(t.t[-1] for t in guest.values())
    rep["alignment"] = {"global_offset_ms": off, "median_position_error_px": None if err == math.inf else round(err, 2),
                        "same_clock": g0 < h1 and h0 < g1}
    if off is None:
        rep["error"] = "could not line the logs up: no remote actor moved in both logs"
        return rep
    lags = defaultdict(list)
    field_eq = defaultdict(lambda: defaultdict(lambda: [0, 0]))
    missed = defaultdict(lambda: defaultdict(lambda: [0, 0]))
    walk = defaultdict(list)
    frozen = defaultdict(lambda: [0, 0])
    shots = defaultdict(lambda: {"host": 0, "drawn": 0, "start_vs_body_ms": [], "frames": [], "native_frames": [],
                                 "held": 0, "aim_error_deg": []})
    for (aid, own), g in guest.items():
        h = host.get((aid, False))
        if own or not h or g.kind not in KIND:
            continue
        k = g.kind
        o, e = actor_offset(h, g, off)
        if e is not None and e < 6.0:
            lags[k].append(o - off)
        # field match at the body's time
        render_fields = [n for n in ("engine208", "frame20a", "sw218", "sw21c", "weapon_sprite", "talk27f", "tilt44")
                         if k in (1, 4) and n in h.f and n in g.f and n not in COMPARE[k]]
        for name in COMPARE[k] + render_fields:
            cnt = field_eq[k][name]
            for i, t in enumerate(g.t):
                j = at(h, t - o)
                if j is None or t - o - h.t[j] > 75:
                    continue
                hv, gv = h.f[name][j], g.f[name][i]
                if k == 2 and name == "flop239":
                    hv, gv = int(hv) & 7, int(gv) & 7
                if name in ANGLES:
                    ok = angle_diff(hv, gv) <= 2.0
                elif name in ("tilt44", "sw218", "sw21c"):
                    ok = abs(hv - gv) <= 2.0
                else:
                    ok = hv == gv
                cnt[0] += ok
                cnt[1] += 1
        # host value runs never drawn near their time
        t0, t1 = g.t[0] - o, g.t[-1] - o
        for name in COMPARE[k]:
            if name not in DISCRETE:
                continue
            for s, en, v in runs(h, name, t0, t1):
                length = en - s
                band = "<50ms" if length < 50 else "50-150ms" if length < 150 else ">150ms"
                lo = bisect.bisect_left(g.t, s + o - 60)
                hi = bisect.bisect_right(g.t, en + o + 60)
                seen = any(g.f[name][q] == v for q in range(lo, hi))
                m = missed[k][f"{name} {band}"]
                m[0] += not seen
                m[1] += 1
        # walk rate and frozen legs while moving
        gs, hs = speeds(g), speeds(h)
        moving_g = [i for i, s in enumerate(gs) if s >= MOVING_PX_S]
        if len(moving_g) >= 30:
            gchanges = sum(1 for a, b in zip(moving_g, moving_g[1:]) if b == a + 1 and g.f["step152"][b] != g.f["step152"][a])
            gdur = sum(g.t[b] - g.t[a] for a, b in zip(moving_g, moving_g[1:]) if b == a + 1)
            hm = [i for i, s in enumerate(hs) if s >= MOVING_PX_S and t0 <= h.t[i] <= t1]
            hchanges = sum(1 for a, b in zip(hm, hm[1:]) if b == a + 1 and h.f["step152"][b] != h.f["step152"][a])
            hdur = sum(h.t[b] - h.t[a] for a, b in zip(hm, hm[1:]) if b == a + 1)
            if gdur > 500 and hdur > 500 and hchanges:
                walk[k].append((gchanges / gdur) / (hchanges / hdur))
            start = None
            for i in range(1, len(g.t)):
                moving = gs[i] >= MOVING_PX_S and g.t[i] - g.t[i - 1] <= 75
                if moving and g.f["step152"][i] == g.f["step152"][i - 1]:
                    start = g.t[i - 1] if start is None else start
                    if g.t[i] - start > FROZEN_MS:
                        a, b = at(h, start - o), at(h, g.t[i] - o)
                        if a is not None and b is not None and len(set(h.f["step152"][a:b + 1])) > 1:
                            frozen[k][0] += 1
                            start = None
                else:
                    start = None
                    frozen[k][1] += moving
        # one-shots: every host start, did the guest draw it, when, how
        gshots = list(one_shots(g, k))
        for name, th, hi_ in one_shots(h, k):
            if th < t0 or th > t1:
                continue
            s = shots[f"{KIND[k]} {name}"]
            guess = th + o
            nearest = bisect.bisect_left(g.t, guess)
            if all(abs(g.t[j] - guess) > 75 for j in (nearest - 1, nearest) if 0 <= j < len(g.t)):
                s.setdefault("unobserved", 0)
                s["unobserved"] += 1
                continue
            s["host"] += 1
            hend, hposes, _ = shot_extent(h, name, hi_, host=True)
            s["native_frames"].append(round((hend - th) / (1000.0 / 60.0)))
            cand = [(abs((tg - o) - th), tg, gi) for n2, tg, gi in gshots if n2 == name and abs((tg - o) - th) < 400]
            if not cand:
                continue
            _, tg, gi = min(cand)
            gshots.remove((name, tg, gi))
            s["drawn"] += 1
            s["start_vs_body_ms"].append(round((tg - o) - th, 1))
            gend, gposes, held = shot_extent(g, name, gi)
            s["frames"].append(gposes)
            s["held"] += held
            if name == "attack" and g.f["aim164"][gi]:
                s["aim_error_deg"].append(round(angle_diff(h.f["aim164"][hi_], g.f["aim164"][gi]), 1))
    # On one PC both logs share the clock, so the body lag is absolute; across two PCs only differences between
    # actors are known (the clocks' offset is folded into the global offset).
    base = off if rep["alignment"].get("same_clock") else 0.0
    for k, v in lags.items():
        rep["body_lag_ms"][KIND[k]] = summary([x + base for x in v])
    for k, d in field_eq.items():
        rep["fields"][KIND[k]] = {n: pct(*c) for n, c in d.items()}
    for k, d in missed.items():
        rep["missed"][KIND[k]] = {n: f"{c[0]}/{c[1]} ({pct(*c)}%)" for n, c in sorted(d.items()) if c[1]}
    for k, v in walk.items():
        rep["walk"][KIND[k]] = summary(v, 2)
    for k, (n, d) in frozen.items():
        rep["frozen"][KIND[k]] = n
    for name, s in sorted(shots.items()):
        rep["one_shots"][name] = {
            "host": s["host"], "drawn": s["drawn"], "unobserved": s.get("unobserved", 0),
            "start_vs_body_ms": summary(s["start_vs_body_ms"]),
            "frames_drawn": summary(s["frames"]), "native_ticks": summary(s["native_frames"]),
            "held_pose": s["held"], "aim_error_deg": summary(s["aim_error_deg"]),
        }
    rep["own"] = own_report(guest, events)
    return rep


def swing_frame(g, j):
    # A drawn frame of a swing: the countdown (guests that play the game's swing write it), or the
    # weapon pose fields older guests faked (fists leave those 0; 0x220/0x224 hold weapon constants).
    return g.f["attack22c"][j] or g.f["sw218"][j] or g.f["sw21c"][j]


def own_report(guest, events):
    own = [g for (aid, o), g in guest.items() if o]
    if not own:
        return {}
    velocities = {g: speeds(g) for g in own}

    def visible_after(t):
        candidates = []
        for track in own:
            i = bisect.bisect_left(track.t, t)
            if i < len(track.t) and track.t[i] - t <= 75:
                candidates.append((track.t[i], track))
        return min(candidates, key=lambda candidate: candidate[0])[1] if candidates else None
    react_walk, react_swing = [], []
    last = (0, 0, 0)
    swings = [t for t, n, _ in events if n == "own_swing"]
    for t, name, v in events:
        if name != "input":
            continue
        g = visible_after(t)
        if g is None:
            last = tuple(v)
            continue
        gs = velocities[g]
        if (v[0] or v[1]) and not (last[0] or last[1]):  # the stick leaves the centre
            i = bisect.bisect_left(g.t, t)
            base = g.f["step152"][i - 1] if 0 < i <= len(g.t) else None
            for j in range(i, min(len(g.t), i + 200)):
                if gs[j] >= MOVING_PX_S or g.f["step152"][j] != base:
                    react_walk.append(round(g.t[j] - t, 1))
                    break
        if (v[2] & 1) and not (last[2] & 1):  # attack pressed
            later = [s for s in swings if -2 <= s - t < 300]  # (older logs stamp the swing in whole ms)
            if later:
                i = bisect.bisect_left(g.t, t)
                for j in range(i, min(len(g.t), i + 60)):
                    if swing_frame(g, j):
                        react_swing.append(round(g.t[j] - t, 1))
                        break
        last = tuple(v)
    drawn = 0
    for s in swings:
        g = visible_after(s)
        if g is not None:
            i, end = bisect.bisect_left(g.t, s), bisect.bisect_left(g.t, s + 300)
            drawn += any(swing_frame(g, j) for j in range(i, end))
    return {"stick_to_first_moving_frame_ms": summary(react_walk), "press_to_first_swing_frame_ms": summary(react_swing),
            "own_swings_started": len(swings), "own_swings_drawn": drawn}


def selected_frames(path, tag):
    # Keep the set of submitted frames for each use of a slot, including static props.
    selected = defaultdict(set)
    with open(path, newline="") as fh:
        for row in csv.reader(fh):
            if row and row[0] == tag and len(row) == (7 if tag == "P" else 8):
                selected[tuple(map(int, row[2:-1]))].add(int(row[-1]))
    return selected


def shared_frames(host_items, guest_items):
    items = {"observed_on_both": 0, "matched_multiframe": 0, "host_frames_unseen": [], "guest_only_frames": []}
    for key in sorted(host_items.keys() & guest_items.keys()):
        native, drawn = host_items[key], guest_items[key]
        items["observed_on_both"] += 1
        items["matched_multiframe"] += len(native) > 1 and native == drawn
        for field, values in (("host_frames_unseen", native - drawn), ("guest_only_frames", drawn - native)):
            if values:
                items[field].append({"identity": key, "sprites": sorted(values)})
    return items


def render_coverage(host, guest, host_items, guest_items, host_layers, guest_layers):
    weapons = []
    for (identity, own), drawn in guest.items():
        native = host.get((identity, False))
        if native is None or "weapon" not in native.f or "weapon" not in drawn.f:
            continue
        common = set(native.f["weapon"]) & set(drawn.f["weapon"])
        for weapon in sorted(common - {0}):
            frames = []
            for track in (native, drawn):
                indices = [i for i, w in enumerate(track.f["weapon"]) if w == weapon]
                frames.append({"samples": len(indices), "sprites": sorted({int(track.f["weapon_sprite"][i]) for i in indices}),
                               "engine_samples": sum(bool(track.f["engine208"][i]) for i in indices)})
            weapons.append({"actor": identity, "own": own, "weapon": int(weapon), "host": frames[0], "guest": frames[1]})
    return {"items": shared_frames(host_items, guest_items), "pet_layers": shared_frames(host_layers, guest_layers), "weapons": weapons}


def casing_coverage(host_events, guest_events):
    def counts(events, name):
        return Counter(tuple(fields) for _, tag, fields in events if tag == name)

    emitted = counts(host_events, "casing")
    received = counts(guest_events, "casing")
    drawn = counts(guest_events, "casing-draw")
    return {"host": sum(emitted.values()), "received": sum(received.values()), "drawn": sum(drawn.values()),
            "missing_receipts": sorted((emitted - received).elements()), "missing_draws": sorted((received - drawn).elements()),
            "extra_receipts": sorted((received - emitted).elements()), "extra_draws": sorted((drawn - received).elements())}


def summary(v, nd=1):
    if not v:
        return None
    v = sorted(v)
    q = lambda p: v[min(len(v) - 1, int(p * (len(v) - 1) + 0.5))]
    return {"n": len(v), "median": round(statistics.median(v), nd), "p10": round(q(.1), nd), "p90": round(q(.9), nd),
            "min": round(v[0], nd), "max": round(v[-1], nd)}


def text(rep, label):
    out = [f"== {label}"]
    a = rep["alignment"]
    out.append(f"alignment: offset {a['global_offset_ms']} ms, median position error {a['median_position_error_px']} px")
    if "error" in rep:
        out.append(rep["error"])
        return "\n".join(out)
    for sec in ("body_lag_ms", "walk", "frozen", "fields", "missed", "one_shots", "own", "render_coverage"):
        out.append(f"-- {sec}")
        val = rep[sec]
        if isinstance(val, dict):
            for k, v in val.items():
                out.append(f"  {k}: {json.dumps(v)}")
    return "\n".join(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("host")
    ap.add_argument("guest")
    ap.add_argument("--json")
    ap.add_argument("--label", default="run")
    ap.add_argument("--expect-weapon", type=int, action="append", default=[],
                    help="require multiple identical native and guest sprite choices for this weapon ID")
    ap.add_argument("--expect-item-cycle", action="store_true",
                    help="require at least one item with the same multiple frame IDs on both copies")
    ap.add_argument("--expect-pet-cycle", action="store_true",
                    help="require at least one pet layer with the same multiple sprite IDs on both copies")
    ap.add_argument("--expect-held-sprite", type=int, nargs=2, action="append", default=[], metavar=("WEAPON", "SPRITE"),
                    help="require the specified sprite in identical host and guest frame sets for the same actor and weapon")
    ap.add_argument("--expect-casings", action="store_true",
                    help="in a shared-room gun fixture, require every ejected casing to reach the guest draw pass once")
    args = ap.parse_args()
    host, host_events = load(args.host, "H")
    guest, events = load(args.guest, "G")
    if not host or not guest:
        sys.exit("empty log: run both copies with DRTC_TEST_ANIM_LOG=1")
    rep = compare(host, guest, events)
    rep["render_coverage"] = render_coverage(host, guest, selected_frames(args.host, "P"), selected_frames(args.guest, "P"),
                                            selected_frames(args.host, "L"), selected_frames(args.guest, "L"))
    rep["render_coverage"]["casings"] = casing_coverage(host_events, events)
    rep["label"] = args.label
    print(text(rep, args.label))
    if args.json:
        with open(args.json, "w") as fh:
            json.dump(rep, fh, indent=1)
    coverage = rep["render_coverage"]
    failures = []
    casings = coverage["casings"]
    if args.expect_casings and (not casings["host"] or any(casings[field] for field in
            ("missing_receipts", "missing_draws", "extra_receipts", "extra_draws"))):
        failures.append("Casing emissions, receipts and first draws differ or no casings were emitted")
    if args.expect_item_cycle and not coverage["items"]["matched_multiframe"]:
        failures.append("No shared changing item sprite set")
    if args.expect_pet_cycle and not coverage["pet_layers"]["matched_multiframe"]:
        failures.append("No shared changing pet layer")
    for wid, sprite in args.expect_held_sprite:
        if not any(w["weapon"] == wid and sprite in w["host"]["sprites"] and
                   w["host"]["sprites"] == w["guest"]["sprites"] for w in coverage["weapons"]):
            failures.append(f"No matching held sprite {sprite} for weapon {wid}")
    for wid in args.expect_weapon:
        if not any(w["weapon"] == wid and len(w["host"]["sprites"]) > 1 and
                   w["host"]["sprites"] == w["guest"]["sprites"] for w in coverage["weapons"]):
            failures.append(f"No shared changing sprite set for weapon {wid}")
    if failures:
        sys.exit("\n".join(failures))


if __name__ == "__main__":
    main()
