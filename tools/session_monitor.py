"""Read opt-in Protocol 74 telemetry. Emit aggregate numbers only, never raw log lines.

Use --watch for live profiles, or --pair for archived _p1 and _p2 bench logs.
Each computer has an independent clock. Never infer one-way lag by subtracting them.
"""
import argparse
from collections import Counter
import json
import math
from pathlib import Path
import time


class Metrics:
    def __init__(self):
        self.counts = Counter()
        self.errors = Counter()

    def consume(self, name, line):
        if name == "online":
            for token, key in (
                (b"test: recovery hold ended", "recoveries"),
                (b"test: door prediction confirmed", "door_confirmations"),
                (b"test: door prediction rollback", "door_rollbacks"),
                (b"test: door walk crossing", "bench_crossings"),
                (b"test: guest view room", "view_changes"),
                (b"(guest first)", "guest_first"),
            ):
                if token in line:
                    self.counts[key] += 1
            return
        if not line.startswith((b"E,", b"T,", b"S,")):
            return
        fields = line.strip().split(b",")
        c = self.counts
        if fields[0] == b"E":
            if fields[2] == b"own-reconcile":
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
    def __init__(self, root, suffix=""):
        self.paths = {key: root / (key + suffix + ext) for key, ext in
                      (("online", ".log"), ("anim_log", ".csv"), ("net_telemetry", ".csv"))}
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
    ap.add_argument("--pair", action="store_true")
    ap.add_argument("--watch", type=int, default=0, metavar="SECONDS")
    args = ap.parse_args()
    monitors = [Monitor(root, suffix) for root in args.profiles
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
