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
    __slots__ = ("t", "x", "y", "f", "kind", "seat", "src", "boarded", "draw_layer", "draw_order", "tick")

    def __init__(self):
        self.t, self.x, self.y, self.f = [], [], [], defaultdict(list)
        self.boarded, self.draw_layer, self.draw_order, self.tick = [], [], [], []
        self.kind = self.seat = self.src = None


def load(path, side, *, view_states=None):
    # Only the live attack comparison opts in. Keep raw logs, older traces
    # and the full animation audit unchanged.
    backdrop = None
    annotated = view_states is not None and side == "G"
    tracks, events, cameras, fx_rows = defaultdict(Track), [], [], []
    with open(path, newline="") as fh:
        r = csv.reader(fh)
        head = next(r)
        col = {n: i for i, n in enumerate(head)}
        has_boarded = "boarded" in col
        has_layer = "draw_layer" in col
        has_order = "draw_order" in col
        for row in r:
            if not row:
                continue
            tag = row[0]
            if tag == "E":
                events.append((int(row[1]) / 1000.0, row[2], [int(v) for v in row[3:6]]))
                if annotated and row[2] == "guest-view-state":
                    epoch, room, phase = events[-1][2]
                    if phase not in (0, 1, 2):
                        raise ValueError("Unexpected guest view state")
                    view_states[("live_frames", "fade_frames", "backdrop_frames")[phase]] += 1
                    backdrop = (epoch, room, int(row[1])) if phase == 2 else None
                continue
            if tag == "C" and len(row) >= 11 and row[1] == side:
                cameras.append({
                    "t": int(row[2]) / 1000.0, "epoch": int(row[3]), "room": int(row[4]),
                    "cx": float(row[5]), "cy": float(row[6]), "vw": float(row[7]), "vh": float(row[8]),
                    "scale": float(row[9]), "preview": int(row[10]),
                })
                continue
            if tag == "F" and len(row) >= 17 and row[1] == side:
                fx_rows.append({
                    "t": int(row[2]) / 1000.0, "epoch": int(row[3]), "room": int(row[4]),
                    "kind": int(row[5]), "sprite": int(row[6]), "layer": int(row[7]), "pass_layer": int(row[8]),
                    "x": float(row[9]), "y": float(row[10]), "angle": int(row[11]) * 0.1,
                    "sx": int(row[12]), "sy": int(row[13]), "upd": row[14], "draw": row[15],
                    "captured": int(row[16]), "seq": int(row[17]) if len(row) > 17 else None,
                })
                continue
            if tag != side or len(row) != len(head):
                continue
            src = int(row[col["src"]])
            if side == "G" and src == 3:
                continue  # previews of another room are not the live view
            # Older logs have no generation or room. Keep their original ID-based comparison.
            identity = tuple(int(row[col[n]]) for n in ("epoch", "room", "id", "generation", "kind", "pet_bank") if n in col)
            if (backdrop and "epoch" in col and "room" in col and identity[:2] == backdrop[:2]
                    and 0 <= int(row[col["t_us"]]) - backdrop[2] < 100000):
                if int(row[col["kind"]]) == 2:
                    view_states["backdrop_zombies"] += 1
                    view_states["backdrop_active"] += int(int(row[col["attack22c"]]) > 0)
                continue
            key = (identity, side == "G" and src == 0)
            tr = tracks[key]
            tr.kind, tr.seat, tr.src = int(row[col["kind"]]), int(row[col["seat"]]), src
            tr.t.append(int(row[col["t_us"]]) / 1000.0)
            tr.tick.append(int(row[col["tick"]]))
            tr.x.append(float(row[col["x"]]))
            tr.y.append(float(row[col["y"]]))
            tr.boarded.append(int(row[col["boarded"]]) if has_boarded else 0)
            tr.draw_layer.append(int(row[col["draw_layer"]]) if has_layer else 0)
            tr.draw_order.append(int(row[col["draw_order"]]) if has_order else 0)
            for n in FIELDS + [n for n in ("weapon", "weapon_sprite") if n in col]:
                tr.f[n].append(float(row[col[n]]))
    return tracks, events, cameras, fx_rows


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


def camera_at(cams, t):
    if not cams:
        return None
    ts = [c["t"] for c in cams]
    i = bisect.bisect_right(ts, t) - 1
    if i < 0 or t - cams[i]["t"] > 150.0:
        return None
    return cams[i]


def in_view(cam, x, y, margin=16.0):
    if cam is None or cam["preview"]:
        return False
    return abs(x - cam["cx"]) <= max(0.0, cam["vw"] * 0.5 - margin) and abs(y - cam["cy"]) <= max(0.0, cam["vh"] * 0.5 - margin)


def host_accounting(host, guest, guest_cams, off):
    """Build expected-visible list from host tracks in the guest's comparable view and account for every item."""
    if off is None:
        return {"error": "unaligned"}
    guest_by_id = {}
    for (aid, own), g in guest.items():
        guest_by_id.setdefault(aid, []).append((own, g))
    cam_ts = [c["t"] for c in guest_cams]
    live_rooms = {(c["epoch"], c["room"]) for c in guest_cams if not c["preview"]}

    def gcam_at(tg):
        if not guest_cams:
            return None
        i = bisect.bisect_right(cam_ts, tg) - 1
        if i < 0 or tg - guest_cams[i]["t"] > 150.0:
            return None
        return guest_cams[i]

    expected_visible = []
    matched = []
    host_only = []
    boarded_controls = []
    boarded_leaks = []
    camera_culled = []
    other_room = []

    for (aid, _), h in sorted(host.items()):
        if h.kind not in (1, 2, 3, 4):
            continue
        epoch = aid[0] if len(aid) >= 2 else None
        room = aid[1] if len(aid) >= 2 else None
        if live_rooms and (epoch, room) not in live_rooms:
            other_room.append({"identity": aid, "kind": h.kind})
            continue
        vis_samples = 0
        boarded_samples = 0
        unboarded_samples = 0
        for i, th in enumerate(h.t):
            tg = th + off
            cam = gcam_at(tg)
            if cam is None or cam["preview"] or (epoch is not None and (cam["epoch"] != epoch or cam["room"] != room)):
                continue
            if h.boarded[i]:
                boarded_samples += 1
            else:
                unboarded_samples += 1
                if in_view(cam, h.x[i], h.y[i], margin=20.0):
                    vis_samples += 1
        g_entries = guest_by_id.get(aid, [])
        # Check whether guest drew this actor while host had it boarded
        if boarded_samples and g_entries:
            for _, g in g_entries:
                leaked = 0
                for gi, tg in enumerate(g.t):
                    hi = at(h, tg - off)
                    if hi is not None and abs((tg - off) - h.t[hi]) <= 40.0 and h.boarded[hi]:
                        # Require sustained leak (>3 consecutive samples) to ignore 1-tick boarding edge
                        leaked += 1
                if leaked >= 6:
                    boarded_leaks.append({"identity": aid, "kind": h.kind, "leaked_frames": leaked})
        if boarded_samples > 0 and unboarded_samples == 0:
            boarded_controls.append({"identity": aid, "kind": h.kind, "boarded_ticks": boarded_samples,
                                     "drawn_on_guest": bool(g_entries)})
            continue
        if guest_cams and vis_samples < 4:
            camera_culled.append({"identity": aid, "kind": h.kind, "visible_ticks": vis_samples})
            continue
        expected_visible.append({"identity": aid, "kind": h.kind, "visible_ticks": vis_samples})
        if g_entries:
            matched.append({"identity": aid, "kind": h.kind, "visible_ticks": vis_samples})
        else:
            host_only.append({"identity": aid, "kind": h.kind, "visible_ticks": vis_samples})

    guest_only = []
    for (aid, own), g in sorted(guest.items()):
        if (aid, False) not in host:
            guest_only.append({"identity": aid, "kind": g.kind, "own": own, "frames": len(g.t)})

    return {
        "expected_visible": len(expected_visible),
        "matched": len(matched),
        "host_only": host_only,
        "guest_only": guest_only,
        "boarded_controls": len(boarded_controls),
        "boarded_leaks": boarded_leaks,
        "camera_culled": len(camera_culled),
        "other_room": len(other_room),
    }


def occlusion_audit(host, guest, off):
    """Check draw-order agreement on overlapping visible actor pairs in the same room."""
    if off is None:
        return {"pairs_checked": 0, "inversions": []}
    by_room_g = defaultdict(list)
    for (aid, _), g in guest.items():
        h = host.get((aid, False))
        if not h or g.kind not in (1, 2, 3, 4) or len(aid) < 2:
            continue
        by_room_g[(aid[0], aid[1])].append((aid, h, g))
    pairs_checked = 0
    inversions = []
    for (epoch, room), tracks in by_room_g.items():
        # Sample every ~100 ms across guest tracks in this room
        if len(tracks) < 2:
            continue
        t_min = min(g.t[0] for _, _, g in tracks)
        t_max = max(g.t[-1] for _, _, g in tracks)
        t = t_min
        while t <= t_max:
            active = []
            for aid, h, g in tracks:
                gi = at(g, t)
                if gi is None or abs(t - g.t[gi]) > 35.0:
                    continue
                hi = at(h, t - off)
                if hi is None or abs((t - off) - h.t[hi]) > 45.0 or h.boarded[hi]:
                    continue
                if h.draw_order[hi] < 0:
                    continue
                active.append((aid, h.x[hi], h.y[hi], h.draw_layer[hi], h.draw_order[hi],
                               g.x[gi], g.y[gi], g.draw_layer[gi], g.draw_order[gi]))
            for i in range(len(active)):
                for j in range(i + 1, len(active)):
                    a, b = active[i], active[j]
                    # Only score overlapping pairs with unambiguous vertical/layer separation (>3 px or diff layer)
                    if abs(a[1] - b[1]) <= 24.0 and abs(a[2] - b[2]) <= 20.0:
                        if a[3] == b[3] and abs(a[2] - b[2]) < 3.0:
                            continue
                        if a[4] == b[4] or a[8] == b[8]:
                            continue
                        pairs_checked += 1
                        h_lt = a[4] < b[4]
                        g_lt = a[8] < b[8]
                        if h_lt != g_lt:
                            inversions.append({
                                "epoch": epoch, "room": room, "t_ms": round(t, 1),
                                "a": a[0], "b": b[0],
                                "host_layers": [a[3], b[3]], "guest_layers": [a[7], b[7]],
                                "host_order": [a[4], b[4]], "guest_order": [a[8], b[8]],
                            })
            t += 100.0
    return {"pairs_checked": pairs_checked, "inversion_count": len(inversions), "inversions": inversions[:20]}


def wheel_audit(host_events, guest_events, off):
    """Compare car arrival wheel transitions and camera-relative car framing."""
    hw = [(t, c) for t, n, (_, _, c) in host_events if n == "wheel-tick"]
    gw = [(t, c) for t, n, (_, _, c) in guest_events if n == "wheel-tick"]
    h_changes = sum(1 for a, b in zip(hw, hw[1:]) if a[1] != b[1])
    g_changes = sum(1 for a, b in zip(gw, gw[1:]) if a[1] != b[1])
    h_vals = sorted({c for _, c in hw})
    g_vals = sorted({c for _, c in gw})
    # Car-view camera-relative errors when aligned
    hcv = [(t, a / 100.0, b / 100.0) for t, n, (a, b, _) in host_events if n == "car-view"]
    gcv = [(t, a / 100.0, b / 100.0) for t, n, (a, b, _) in guest_events if n == "car-view"]
    cam_errs = []
    if off is not None and hcv and gcv:
        hts = [x[0] for x in hcv]
        for tg, gx, gy in gcv:
            hi = bisect.bisect_right(hts, tg - off) - 1
            if hi >= 0 and abs((tg - off) - hts[hi]) <= 50.0:
                cam_errs.append(round(math.hypot(gx - hcv[hi][1], gy - hcv[hi][2]), 2))
    return {
        "host_samples": len(hw), "guest_samples": len(gw),
        "host_changes": h_changes, "guest_changes": g_changes,
        "host_wheel_values": h_vals, "guest_wheel_values": g_vals,
        "suppressed_wheels": [v for v in h_vals if v not in g_vals],
        "car_view_offset_err_px": summary(cam_errs, 2),
    }


FX_KIND = {0: "uncaptured", 1: "gun", 2: "trail", 3: "swoosh", 4: "burst", 5: "smoke", 6: "impact", 7: "gib", 8: "debris"}


def expected_pass_layer(native_layer):
    # Native particle layers: 3 after map layer 0 (loop layer=1), 2 after map layer 1 (loop layer=2),
    # 1 after map layer 2 (loop layer=3), 0 after map layer 4 (loop post=0).
    return {0: 0, 1: 3, 2: 2, 3: 1}.get(native_layer, native_layer)


def fx_audit(host_fx, guest_fx, host_events, guest_events, guest_cams, off):
    """Audit captured CombatFx (matched, missing, extra, layer pass, timing, stale room) + uncaptured particle census."""
    cam_ts = [c["t"] for c in guest_cams]

    def gcam_at(tg):
        if not guest_cams:
            return None
        i = bisect.bisect_right(cam_ts, tg) - 1
        if i < 0 or tg - guest_cams[i]["t"] > 150.0:
            return None
        return guest_cams[i]

    captured_h = [f for f in host_fx if f["captured"] == 1]
    uncaptured_h = [f for f in host_fx if f["captured"] == 0]
    uncaptured_census = Counter((f["upd"], f["draw"], f["layer"], f["room"]) for f in uncaptured_h)
    uncaptured_sprites = defaultdict(set)
    for f in uncaptured_h:
        uncaptured_sprites[(f["upd"], f["draw"], f["layer"])].add(f["sprite"])

    # Pipeline trace counters
    h_sent = sum(b for _, n, (_, b, _) in host_events if n == "combat-fx-send")
    g_recv_ok = sum(b for _, n, (_, b, c) in guest_events if n == "combat-fx-recv" and c == 1)
    g_recv_drop = sum(b for _, n, (_, b, c) in guest_events if n == "combat-fx-recv" and c == 0)

    # Layer-pass & stale-room checks on guest FX
    layer_mismatches = []
    stale_room_fx = []
    for gf in guest_fx:
        exp_pass = expected_pass_layer(gf["layer"])
        if gf["pass_layer"] != exp_pass:
            layer_mismatches.append({"kind": FX_KIND.get(gf["kind"], gf["kind"]), "sprite": gf["sprite"],
                                     "native_layer": gf["layer"], "actual_pass": gf["pass_layer"], "expected_pass": exp_pass})
        cam = gcam_at(gf["t"])
        if cam is not None and not cam["preview"] and (cam["epoch"] != gf["epoch"] or cam["room"] != gf["room"]):
            stale_room_fx.append({"t_ms": round(gf["t"], 1), "fx_room": gf["room"], "cam_room": cam["room"],
                                  "kind": FX_KIND.get(gf["kind"], gf["kind"]), "sprite": gf["sprite"]})

    # Host -> Guest pairing on captured FX inside guest's comparable view (bisect-indexed for O(N log M))
    exact = bool(captured_h and guest_fx) and all(
        f.get("seq") is not None for rows in (captured_h, guest_fx) for f in rows)

    def fx_key(f):
        key = (f["epoch"], f["room"], f["kind"], f["sprite"])
        # Old logs lack frame identity. Never call a nearby reuse of the
        # same sprite a match when both ends have a capture sequence.
        if exact:
            key += (f["seq"], f["layer"], f["x"], f["y"], f["angle"], f["sx"], f["sy"])
        return key

    by_key_g = defaultdict(list)
    for gf in guest_fx:
        by_key_g[fx_key(gf)].append(gf)
    by_key_g_ts = {}
    for key, lst in by_key_g.items():
        lst.sort(key=lambda x: x["t"])
        by_key_g_ts[key] = [x["t"] for x in lst]

    eligible_h = 0
    matched_h = 0
    host_only_fx = []
    timing_vs_body = []
    pos_errs = []
    by_kind = defaultdict(lambda: {"host_eligible": 0, "guest_matched": 0, "guest_drawn": 0})
    for gf in guest_fx:
        by_kind[FX_KIND.get(gf["kind"], str(gf["kind"]))]["guest_drawn"] += 1

    if off is not None:
        for hf in captured_h:
            tg_exp = hf["t"] + off
            cam = gcam_at(tg_exp)
            if cam is not None and (cam["preview"] or cam["epoch"] != hf["epoch"] or cam["room"] != hf["room"] or not in_view(cam, hf["x"], hf["y"], margin=12.0)):
                continue
            eligible_h += 1
            kname = FX_KIND.get(hf["kind"], str(hf["kind"]))
            by_kind[kname]["host_eligible"] += 1
            key = fx_key(hf)
            cands = by_key_g.get(key)
            best = None
            if cands:
                ts_arr = by_key_g_ts[key]
                lo = bisect.bisect_left(ts_arr, tg_exp - 250.0)
                hi = bisect.bisect_left(ts_arr, tg_exp + 250.001)
                for j in range(lo, hi):
                    gf = cands[j]
                    dt = (gf["t"] - off) - hf["t"]
                    dist = math.hypot(gf["x"] - hf["x"], gf["y"] - hf["y"])
                    score = (abs(dt), dist)
                    if best is None or score < best[0]:
                        best = (score, dt, dist)
            if best is not None:
                matched_h += 1
                by_kind[kname]["guest_matched"] += 1
                timing_vs_body.append(round(best[1], 1))
                pos_errs.append(round(best[2], 2))
            else:
                if len(host_only_fx) < 30:
                    host_only_fx.append({"t_ms": round(hf["t"], 1), "room": hf["room"], "kind": kname,
                                         "sprite": hf["sprite"], "layer": hf["layer"], "x": hf["x"], "y": hf["y"]})

    guest_only_fx = []
    draw_offsets = []
    draw_age = []
    unpaired_draws = 0
    missing_sequence = 0
    host_sources = {(f["epoch"], f["room"], f["seq"]) for f in captured_h} if exact else set()
    if off is not None:
        by_key_h = defaultdict(list)
        for hf in captured_h:
            by_key_h[fx_key(hf)].append(hf["t"])
        for lst in by_key_h.values():
            lst.sort()
        for gf in guest_fx:
            key = fx_key(gf)
            ts_arr = by_key_h.get(key)
            th_exp = gf["t"] - off
            found = False
            if ts_arr:
                idx = bisect.bisect_left(ts_arr, th_exp)
                if (idx < len(ts_arr) and abs(ts_arr[idx] - th_exp) <= 350.0) or (idx > 0 and abs(ts_arr[idx - 1] - th_exp) <= 350.0):
                    found = True
            if exact and ts_arr:
                # Include every displayed repeat, even when the host frame was
                # outside the interpolated camera or beyond the legacy time window.
                nearest = min(ts_arr, key=lambda t: abs(t - th_exp))
                draw_offsets.append(round(th_exp - nearest, 1))
                draw_age.append(round(gf["t"] - nearest, 1))
                found = True
            if not found:
                unpaired_draws += 1
                if exact and (gf["epoch"], gf["room"], gf["seq"]) not in host_sources:
                    missing_sequence += 1
                if len(guest_only_fx) < 30:
                    guest_only_fx.append({"t_ms": round(gf["t"], 1), "room": gf["room"],
                                          "kind": FX_KIND.get(gf["kind"], gf["kind"]), "sprite": gf["sprite"]})

    return {
        "identity": "sequence and sprite" if exact else "legacy time estimate",
        "all_draw_offsets_ms": summary(draw_offsets, 1),
        "draws_over_200ms": sum(abs(dt) > 200 for dt in draw_offsets) if exact and off is not None else None,
        # Requires both processes to share the same monotonic clock.
        "same_clock_draw_age_ms": summary(draw_age, 1),
        "same_clock_over_200ms": sum(dt > 200 for dt in draw_age) if exact and off is not None else None,
        "unpaired_draws": unpaired_draws,
        "unpaired_no_host_sequence": missing_sequence if exact and off is not None else None,
        "unpaired_in_host_sequence": unpaired_draws - missing_sequence if exact and off is not None else None,
        "pipeline": {"host_captured": len(captured_h), "host_sent_sprites": h_sent,
                     "guest_recv_accepted": g_recv_ok, "guest_recv_dropped_room": g_recv_drop,
                     "guest_drawn": len(guest_fx)},
        "host_eligible": eligible_h, "guest_matched": matched_h,
        "by_kind": dict(by_kind),
        "timing_vs_body_ms": summary(timing_vs_body, 1),
        "position_error_px": summary(pos_errs, 2),
        "host_only_fx": host_only_fx, "guest_only_fx": guest_only_fx,
        "layer_mismatch_count": len(layer_mismatches), "layer_mismatches": layer_mismatches[:15],
        "stale_room_fx": stale_room_fx[:15],
        "uncaptured_native_particles": [
            {"upd": upd, "draw": drw, "layer": lay, "room": rm, "samples": cnt,
             "sprites": sorted(uncaptured_sprites[(upd, drw, lay)])[:10]}
            for (upd, drw, lay, rm), cnt in uncaptured_census.most_common(25)
        ],
    }


def compare(host, guest, events, host_events=None, guest_cams=None, host_fx=None, guest_fx=None):
    rep = {"body_lag_ms": {}, "fields": {}, "missed": {}, "walk": {}, "frozen": {}, "one_shots": {}, "own": {}}
    off, err = global_offset(host, guest)
    h0, h1 = min(t.t[0] for t in host.values()), max(t.t[-1] for t in host.values())
    g0, g1 = min(t.t[0] for t in guest.values()), max(t.t[-1] for t in guest.values())
    rep["alignment"] = {"global_offset_ms": off, "median_position_error_px": None if err == math.inf else round(err, 2),
                        "same_clock": g0 < h1 and h0 < g1}
    if off is None:
        rep["error"] = "could not line the logs up: no remote actor moved in both logs"
        return rep
    rep["host_accounting"] = host_accounting(host, guest, guest_cams or [], off)
    rep["occlusion"] = occlusion_audit(host, guest, off)
    rep["wheels"] = wheel_audit(host_events or [], events, off)
    rep["combat_fx"] = fx_audit(host_fx or [], guest_fx or [], host_events or [], events, guest_cams or [], off)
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
    rec_errs = [v[0] / 100.0 for _, n, v in events if n == "own-reconcile"]
    rec_snaps = max((v[1] for _, n, v in events if n == "own-reconcile"), default=0)
    rec_corrs = max((v[2] for _, n, v in events if n == "own-reconcile"), default=0)
    return {"stick_to_first_moving_frame_ms": summary(react_walk), "press_to_first_swing_frame_ms": summary(react_swing),
            "own_swings_started": len(swings), "own_swings_drawn": drawn,
            "reconcile_err_px": summary(rec_errs, 2), "reconcile_snaps": rec_snaps, "reconcile_corrections": rec_corrs}


def selected_frames(path, tag):
    # Keep the set of submitted frames for each use of a slot, including static props.
    selected = defaultdict(set)
    with open(path, newline="") as fh:
        for row in csv.reader(fh):
            if row and row[0] == tag and len(row) == (7 if tag == "P" else 8):
                selected[tuple(map(int, row[2:-1]))].add(int(row[-1]))
    return selected


def shared_frames(host_items, guest_items):
    items = {"observed_on_both": 0, "matched_multiframe": 0, "host_only_keys": [], "guest_only_keys": [],
             "host_frames_unseen": [], "guest_only_frames": []}
    for key in sorted(host_items.keys() - guest_items.keys()):
        items["host_only_keys"].append({"identity": key, "sprites": sorted(host_items[key])})
    for key in sorted(guest_items.keys() - host_items.keys()):
        items["guest_only_keys"].append({"identity": key, "sprites": sorted(guest_items[key])})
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
    for sec in ("host_accounting", "occlusion", "wheels", "combat_fx", "body_lag_ms", "walk", "frozen", "fields", "missed", "one_shots", "own", "render_coverage"):
        if sec not in rep:
            continue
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
    ap.add_argument("--audit-strict", action="store_true",
                    help="fail on host-only visible actors, guest-only phantom actors, boarded leaks, occlusion swaps, suppressed wheels, delayed swings, or FX mismatches")
    ap.add_argument("--max-swing-delay-ms", type=float, default=120.0,
                    help="maximum |median| swing start vs body offset (ms) under --audit-strict")
    args = ap.parse_args()
    host, host_events, host_cams, host_fx = load(args.host, "H")
    guest, events, guest_cams, guest_fx = load(args.guest, "G")
    if not host or not guest:
        sys.exit("empty log: run both copies with DRTC_TEST_ANIM_LOG=1")
    rep = compare(host, guest, events, host_events, guest_cams, host_fx, guest_fx)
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
    if args.audit_strict and "error" not in rep:
        ha = rep.get("host_accounting", {})
        if ha.get("host_only"):
            failures.append(f"HOST_ONLY_ACTOR: {len(ha['host_only'])} eligible visible host actors missing on guest")
        if ha.get("guest_only"):
            failures.append(f"GUEST_ONLY_ACTOR: {len(ha['guest_only'])} guest-only actors absent on host")
        if ha.get("boarded_leaks"):
            failures.append(f"BOARDED_ACTOR_DRAWN: {len(ha['boarded_leaks'])} boarded actors leaked onto guest draw")
        occ = rep.get("occlusion", {})
        if occ.get("inversion_count", 0) > 0:
            failures.append(f"OCCLUSION_SWAP: {occ['inversion_count']} overlapping draw-order inversions")
        wh = rep.get("wheels", {})
        if wh.get("suppressed_wheels"):
            failures.append(f"WHEEL_SUPPRESSED: host wheel values {wh['suppressed_wheels']} never drawn on guest")
        fx = rep.get("combat_fx", {})
        if fx.get("layer_mismatch_count", 0) > 0:
            failures.append(f"FX_LAYER_MISMATCH: {fx['layer_mismatch_count']} guest combat FX drawn on wrong layer pass")
        if fx.get("stale_room_fx"):
            failures.append(f"FX_STALE_ROOM: {len(fx['stale_room_fx'])} combat FX drawn for wrong room/epoch")
        if fx.get("host_only_fx"):
            failures.append(f"FX_MISSING: {len(fx['host_only_fx'])} eligible captured combat FX missing on guest")
        for shot_name, sd in rep.get("one_shots", {}).items():
            if "attack" in shot_name and sd.get("start_vs_body_ms") and abs(sd["start_vs_body_ms"]["median"]) > args.max_swing_delay_ms:
                failures.append(f"SWING_DELAY_EXCESS: {shot_name} median {sd['start_vs_body_ms']['median']} ms > {args.max_swing_delay_ms} ms")
    if failures:
        sys.exit("\n".join(failures))


if __name__ == "__main__":
    main()
