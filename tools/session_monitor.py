"""Read opt-in session telemetry. Emit aggregate numbers only, never raw log lines.

Use --watch for live profiles, or --pair for archived _p1 and _p2 bench logs.
Each computer has an independent clock. Never infer one-way lag by subtracting them.
"""
import argparse
from collections import Counter, OrderedDict
import json
import math
from pathlib import Path
import time


class Metrics:
    def __init__(self):
        self.counts = Counter()
        self.errors = Counter()
        self.damage_keys = OrderedDict()
        self.playout = None
        self.pending_inputs = OrderedDict()
        self.echo_times = Counter()
        self.last_send = None
        self.render_gaps = Counter()

    def consume(self, name, line):
        if name == "online":
            prefix = b"test: recovery hold ended after "
            if prefix in line:
                value = line.partition(prefix)[2].partition(b" ")[0]
                if value.isdigit() and len(value) <= 12:
                    self.counts["max_hold_ms"] = max(self.counts["max_hold_ms"], int(value))
            for token, key in (
                (b"DEATH ERROR", "native_error_panels"),
                (b"test: native access fault", "native_access_faults"),
                (b"test: guest fault ", "native_access_faults"),
                (b"test: recovery scene matched", "restored_scenes"),
                (b"test: recovery scene differed", "recovery_mismatches"),
                (b"test: recovery hold ended", "recoveries"),
                (b"test: resume countdown started", "resume_countdowns"),
                (b"test: door prediction confirmed", "door_confirmations"),
                (b"test: door prediction rollback", "door_rollbacks"),
                (b"test: door walk crossing", "bench_crossings"),
                (b"test: guest view room", "view_changes"),
                (b"(guest first)", "guest_first"),
            ):
                if token in line:
                    self.counts[key] += 1
            return
        if line.startswith(b"D,"):
            # D,time,epoch,tick,room,seat,shot,source,serial,target,generation,amount,before,after,valid
            fields = list(map(int, line.strip().split(b",")[1:]))
            if len(fields) != 14:
                raise ValueError("damage field count")
            _, epoch, _, room, seat, shot, source, serial, target, gen, _, before, after, valid = fields
            if not valid or not serial or seat not in range(1, 5) or shot not in (0, 1):
                self.counts["damage_unresolved"] += 1
                return
            key = (epoch, room, seat, shot, source, serial, target, gen)
            tag = f"p{seat}_" + ("shot" if shot else "melee")
            self.counts[tag + "_calls"] += 1
            if key in self.damage_keys:
                self.counts[tag + "_repeat_calls"] += 1
            lost = max(before, 0) - max(after, 0)
            if lost > 0:
                self.counts[tag + "_damage"] += 1
                self.counts[tag + "_hp_lost"] += lost
                if self.damage_keys.get(key):
                    self.counts[tag + "_duplicate_damage"] += 1
            self.damage_keys[key] = lost > 0 or self.damage_keys.get(key, False)
            self.damage_keys.move_to_end(key)
            if len(self.damage_keys) > 4096:
                self.damage_keys.popitem(last=False)
            return
        if not line.startswith((b"E,", b"T,", b"S,")):
            return
        fields = line.strip().split(b",")
        c = self.counts
        if fields[0] == b"E":
            if fields[2] == b"input-send":
                key = tuple(map(int, fields[3:5]))
                stamp = int(fields[1])
                # Acknowledgment percentiles alone miss a stopped sender.
                # Gaps include intentional pauses. Correlate with the session log.
                if self.last_send and self.last_send[0] == key[0]:
                    gap = (stamp - self.last_send[1]) // 1000
                    if gap >= 250:
                        c["input_gaps"] += 1
                        c["input_gap_max_ms"] = max(c["input_gap_max_ms"], gap)
                self.last_send = (key[0], stamp)
                self.pending_inputs[key] = stamp
                self.pending_inputs.move_to_end(key)
                if len(self.pending_inputs) > 512:
                    self.pending_inputs.popitem(last=False)
                c["input_sends"] += 1
            elif fields[2] == b"input-echo":
                # Both timestamps are on the guest. This is the round trip to
                # an applied input, including host simulation and dispatch.
                start = self.pending_inputs.pop(tuple(map(int, fields[3:5])), None)
                if start is not None and int(fields[1]) >= start:
                    ms = (int(fields[1]) - start + 500) // 1000
                    self.echo_times[min(10000, ms)] += 1
                    c["input_echoes"] += 1
                    c["input_echo_max_ms"] = max(c["input_echo_max_ms"], ms)
            elif fields[2] == b"vote-audio":
                c["vote_mixer_accepted" if int(fields[5]) else "vote_fallback_requested"] += 1
            elif fields[2] == b"playout":
                t = int(fields[1]) // 1000
                raw, delay, room = map(int, fields[3:6])
                c["playout_samples"] += 1
                if self.playout:
                    last, old_raw, old_delay, old_room = self.playout
                    if room == old_room and 0 < t - last <= 1000:
                        self.render_gaps[t - last] += 1
                        if t - last >= 50:
                            c["playout_gaps_50ms"] += 1
                    if room == old_room and 0 <= t - last < 100:
                        for key, jump in (("target", raw - old_raw), ("display", delay - old_delay)):
                            backwards = jump - (t - last)
                            if backwards > 0:
                                c[key + "_rewinds"] += 1
                                c[key + "_max_rewind_ms"] = max(c[key + "_max_rewind_ms"], backwards)
                self.playout = (t, raw, delay, room)
            elif fields[2] == b"own-reconcile":
                error, snaps, corrections = map(int, fields[3:6])
                self.errors[max(0, min(1000000, error))] += 1
                c["samples"] += 1
                c["peak_snap_counter"] = max(c["peak_snap_counter"], snaps)
                c["peak_correction_counter"] = max(c["peak_correction_counter"], corrections)
            elif fields[2] == b"hit-query":
                c["shot_queries" if int(fields[3]) else "swing_queries"] += 1
                c["max_rewind_ms"] = max(c["max_rewind_ms"], int(fields[4]))
            elif fields[2] == b"hit-overlap":
                c["extra_shot_overlaps" if int(fields[3]) else "extra_swing_overlaps"] += 1
            elif fields[2] in (b"hp-shot", b"hp-swing", b"hp-shot-rewind", b"hp-swing-rewind"):
                tag = fields[2].decode("ascii").replace("-", "_")
                c[tag + "_observations"] += 1
                if int(fields[5]) < int(fields[4]):
                    c[tag + "_decreases"] += 1
            elif fields[2] == b"hp-unresolved":
                c["hp_unresolved"] += 1
            elif fields[2] == b"input-buffer":
                c["recovered_steps"] += int(fields[3])
                c["max_queue_ticks"] = max(c["max_queue_ticks"], int(fields[4]))
            elif fields[2] == b"actor-delta":
                c["pose_records_omitted"] += int(fields[3])
                c["actor_records_sent"] += int(fields[4])
        elif fields[0] == b"S":
            c["peak_queue_ms"] = max(c["peak_queue_ms"], max(map(int, fields[2:5])) // 1000)
            c["peak_transport_ping_ms"] = max(c["peak_transport_ping_ms"], int(fields[10]))
        elif fields[0] == b"T":
            typ, lane, n, size = map(int, fields[3:7])
            direction = "tx" if fields[2] == b"tx" else "rx"
            if typ in (52, 53, 54, 57) and lane != 2:
                c["wrong_effect_lane"] += n
            if typ in (33, 36, 14) and lane != 0:
                c["wrong_motion_lane"] += n
            if lane == 1:
                c[direction + "_lane1_body_bytes"] += size
            key = {13: "actor_batches", 14: "input", 33: "player_motion", 36: "actor_motion",
                   52: "text", 53: "glyph", 54: "smoke", 57: "combat_fx"}.get(typ)
            if key:
                c[direction + "_" + key] += n

    def summary(self):
        result = dict(self.counts)
        if self.render_gaps:
            n = sum(self.render_gaps.values())
            result["playout_intervals"] = n
            for pct in (50, 95, 99):
                remaining = math.ceil(n * pct / 100)
                for gap, count in sorted(self.render_gaps.items()):
                    remaining -= count
                    if remaining <= 0:
                        result[f"playout_interval_p{pct}_ms"] = gap
                        break
        if self.echo_times:
            for pct in (50, 95):
                remaining = math.ceil(self.counts["input_echoes"] * pct / 100)
                for ms, count in sorted(self.echo_times.items()):
                    remaining -= count
                    if remaining <= 0:
                        result[f"input_echo_p{pct}_ms"] = ms
                        break
        if self.errors:
            left = math.ceil(.95 * self.counts["samples"])
            for value, n in sorted(self.errors.items()):
                left -= n
                if left <= 0:
                    result["reconcile_p95_px"] = value / 100
                    break
            result["reconcile_max_px"] = max(self.errors) / 100
        return result


class Monitor:
    def __init__(self, root, suffix="", live=False):
        self.paths = {key: root / (key + suffix + ext) for key, ext in
                      (("online", ".log"), ("anim_log", ".csv"), ("net_telemetry", ".csv"))}
        if live:
            self.paths = {"timing": root / "session-timing.csv"}
        self.offsets = {}
        self.metrics = Metrics()

    def read(self):
        if any(p.exists() and p.stat().st_size < self.offsets.get(key, 0)
               for key, p in self.paths.items()):
            self.offsets.clear()
            self.metrics = Metrics()
        for key, path in self.paths.items():
            try:
                with path.open("rb") as f:
                    f.seek(self.offsets.get(key, 0))
                    # Stop at the current file end even if the game is writing continuously.
                    end = path.stat().st_size
                    while f.tell() < end:
                        line = f.readline(8192)
                        if not line or (len(line) < 8192 and not line.endswith(b"\n")):
                            break
                        try:
                            self.metrics.consume(key, line)
                        except (IndexError, ValueError):
                            self.metrics.counts["unreadable_rows"] += 1
                        self.offsets[key] = f.tell()
            except (FileNotFoundError, PermissionError):
                continue
        return self.metrics.summary()


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("profiles", nargs="+", type=Path)
    source = ap.add_mutually_exclusive_group()
    source.add_argument("--pair", action="store_true")
    source.add_argument("--live", action="store_true", help="Read only session-timing.csv from the specified folder")
    ap.add_argument("--watch", type=int, default=0, metavar="SECONDS")
    args = ap.parse_args()
    monitors = [Monitor(root, suffix, args.live) for root in args.profiles
                for suffix in (("_p1", "_p2") if args.pair else ("",))]
    previous = None
    while True:
        current = [m.read() for m in monitors]
        if current != previous:
            print(json.dumps(current, sort_keys=True), flush=True)
            previous = current
        if args.watch <= 0:
            break
        time.sleep(args.watch)
