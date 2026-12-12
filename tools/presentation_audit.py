#!/usr/bin/env python3
"""Repeatable host/guest presentation audit, telemetry summary, and mutation proofs (tests only).

Standard library only. Reuses tools/anim_compare.py and tests/two_copies.ps1.
Never reads or writes real Steam installs, real saves, or personal paths in reports.

Examples:
  # Analyze one captured fixture (host/guest anim_log.csv + optional net_telemetry.csv)
  python tools/presentation_audit.py analyze --host p1/anim_log.csv --guest p2/anim_log.csv \
      --net-host p1/net_telemetry.csv --net-guest p2/net_telemetry.csv --label yallmart-0ms

  # Prove the comparator catches all required injected failures on copies of a real capture
  python tools/presentation_audit.py prove-mutations --host p1/anim_log.csv --guest p2/anim_log.csv
"""
import argparse
import csv
import json
import os
import shutil
import statistics
import subprocess
import sys
import tempfile
from collections import defaultdict
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
sys.path.insert(0, str(SCRIPT_DIR))
import anim_compare  # noqa: E402

TYPE_NAMES = {
    1: "Challenge", 2: "Hello", 3: "Ready", 4: "Ping", 5: "Pong", 6: "Pick", 7: "SeatUpdate",
    8: "Activity", 9: "Award", 10: "Collect", 11: "MissionFrame", 12: "MissionTiles",
    13: "MissionActors", 14: "MissionInput", 15: "MissionEnd", 16: "Appearance", 17: "Resident",
    18: "MenuCommand", 19: "MenuState", 20: "CrewEntry", 21: "VoteOpen", 22: "VoteText",
    23: "VotePick", 24: "VoteMarks", 25: "VoteClose", 26: "LobbyRules", 27: "StatGain",
    28: "LivingSeats", 29: "ReturnLobby", 30: "RoadPause", 31: "Recovery", 32: "VoteRoll",
    33: "PlayerMotion", 34: "MissionTileCol", 35: "MissionActorRemovals", 36: "ActorMotion",
    37: "RoomPrefetch", 38: "TerrainHead", 39: "TerrainDict", 40: "TerrainRuns",
    41: "TerrainLinks", 42: "StaticLight", 43: "LiveLight", 44: "LiveEmitters", 45: "RoomTint",
    46: "BloodEvents", 47: "RoomSigns", 48: "RoadHud", 49: "ReservedReadyUp",
    50: "StartCountdown", 51: "VoteIcon", 52: "FloatText", 53: "PainGlyph", 54: "FireSmoke",
    55: "RoadScenery", 56: "RoadMotion", 57: "CombatFx",
}


def summarize_net_telemetry(path):
    """Summarize opt-in net_telemetry.csv: app bytes/msgs by type & lane, queue delay by lane, Steam transport separate."""
    if not path or not os.path.exists(path):
        return None
    by_type_lane = defaultdict(lambda: {"msgs": 0, "app_bytes": 0, "framed_bytes": 0})
    by_lane = defaultdict(lambda: {"msgs": 0, "app_bytes": 0, "framed_bytes": 0})
    q_ms = {0: [], 1: [], 2: []}
    pend = {0: [], 1: [], 2: []}
    steam_out, steam_in, pings = [], [], []
    ts = []
    with open(path, newline="") as fh:
        r = csv.reader(fh)
        next(r, None)
        for row in r:
            if not row:
                continue
            if row[0] == "T" and len(row) >= 8:
                t_us = int(row[1])
                ts.append(t_us)
                direction = row[2]
                tname = TYPE_NAMES.get(int(row[3]), f"Type{row[3]}")
                lane = int(row[4])
                msgs, app_b, fr_b = int(row[5]), int(row[6]), int(row[7])
                rec = by_type_lane[(direction, tname, lane)]
                rec["msgs"] += msgs
                rec["app_bytes"] += app_b
                rec["framed_bytes"] += fr_b
                lrec = by_lane[(direction, lane)]
                lrec["msgs"] += msgs
                lrec["app_bytes"] += app_b
                lrec["framed_bytes"] += fr_b
            elif row[0] == "S" and len(row) >= 11:
                ts.append(int(row[1]))
                for l in (0, 1, 2):
                    q_ms[l].append(int(row[2 + l]) / 1000.0)
                    pend[l].append(int(row[5 + l]))
                steam_out.append(float(row[8]))
                steam_in.append(float(row[9]))
                pings.append(int(row[10]))
    dur_s = max(1.0, (max(ts) - min(ts)) / 1e6) if len(ts) >= 2 else 1.0
    return {
        "duration_s": round(dur_s, 1),
        "by_lane": {
            f"{d}_lane{l}": {**v, "app_Bps": round(v["app_bytes"] / dur_s, 1)}
            for (d, l), v in sorted(by_lane.items())
        },
        "top_types": [
            {"dir": d, "type": tn, "lane": l, **v, "app_Bps": round(v["app_bytes"] / dur_s, 1)}
            for (d, tn, l), v in sorted(by_type_lane.items(), key=lambda kv: -kv[1]["app_bytes"])[:20]
        ],
        "lane_queue_delay_ms": {f"lane{l}": anim_compare.summary(q_ms[l], 2) for l in (0, 1, 2)},
        "lane_pending_bytes": {f"lane{l}": anim_compare.summary(pend[l], 0) for l in (0, 1, 2)},
        "steam_transport_separate": {
            "out_bytes_per_sec": anim_compare.summary(steam_out, 1),
            "in_bytes_per_sec": anim_compare.summary(steam_in, 1),
            "ping_ms": anim_compare.summary(pings, 1),
        },
    }


def run_compare(host_csv, guest_csv, label="run", strict=False, extra_args=None):
    cmd = [sys.executable, str(SCRIPT_DIR / "anim_compare.py"), str(host_csv), str(guest_csv), "--label", label]
    if strict:
        cmd.append("--audit-strict")
    if extra_args:
        cmd.extend(extra_args)
    with tempfile.NamedTemporaryFile(suffix=".json", delete=False) as tf:
        jpath = tf.name
    try:
        cmd.extend(["--json", jpath])
        proc = subprocess.run(cmd, capture_output=True, text=True)
        data = json.loads(Path(jpath).read_text()) if os.path.exists(jpath) and os.path.getsize(jpath) > 0 else {}
        return proc.returncode, proc.stdout, proc.stderr, data
    finally:
        if os.path.exists(jpath):
            os.remove(jpath)


def prove_mutations(host_csv, guest_csv):
    """Run synthetic mutation proofs on copies of real captures to verify every failure detector works."""
    host_rows = list(csv.reader(open(host_csv, newline="")))
    guest_rows = list(csv.reader(open(guest_csv, newline="")))
    h_head = host_rows[0]
    g_head = guest_rows[0]
    hcol = {n: i for i, n in enumerate(h_head)}
    gcol = {n: i for i, n in enumerate(g_head)}

    # Baseline analysis to locate real entities in the capture
    _, _, _, base = run_compare(host_csv, guest_csv, label="mutation-base", strict=False)
    if "error" in base:
        return {"error": f"Baseline capture unaligned: {base['error']}"}

    results = {}

    def write_and_run(name, mod_h, mod_g, expect_token, extra_args=None, expect_pass=False):
        with tempfile.TemporaryDirectory() as td:
            hp = Path(td) / "host.csv"
            gp = Path(td) / "guest.csv"
            with open(hp, "w", newline="") as fh:
                csv.writer(fh).writerows(mod_h)
            with open(gp, "w", newline="") as fh:
                csv.writer(fh).writerows(mod_g)
            rc, out, err, data = run_compare(hp, gp, label=name, strict=True, extra_args=extra_args)
            combined = (err or "") + "\n" + (out or "")
            if expect_pass:
                ok = expect_token not in combined
            else:
                ok = rc != 0 and expect_token in combined
            results[name] = {
                "passed_proof": ok,
                "expected": f"no {expect_token}" if expect_pass else expect_token,
                "rc": rc,
                "stderr": (err or "").strip().splitlines()[:6],
            }
            return data

    # M1: Remove a whole visible remote actor from guest
    victim_id = None
    g_counts = defaultdict(int)
    for row in guest_rows[1:]:
        if row and row[0] == "G" and len(row) == len(g_head) and int(row[gcol["src"]]) in (1, 2):
            g_counts[(row[gcol["epoch"]], row[gcol["room"]], row[gcol["id"]], row[gcol["generation"]])] += 1
    if g_counts:
        victim_id = max(g_counts.items(), key=lambda kv: kv[1])[0]
        mod_g = [g_head] + [r for r in guest_rows[1:] if not (
            r and r[0] == "G" and len(r) == len(g_head) and
            (r[gcol["epoch"]], r[gcol["room"]], r[gcol["id"]], r[gcol["generation"]]) == victim_id
        )]
        write_and_run("M1_remove_visible_actor", host_rows, mod_g, "HOST_ONLY_ACTOR")
    else:
        results["M1_remove_visible_actor"] = {"passed_proof": False, "reason": "no remote guest actor in capture"}

    # M2: Suppress one wheel frame (value 1) on guest
    has_wheel = any(r and r[0] == "E" and len(r) >= 6 and r[2] == "wheel-tick" and r[5] == "1" for r in host_rows[1:])
    if has_wheel:
        mod_g = [g_head] + [r for r in guest_rows[1:] if not (r and r[0] == "E" and len(r) >= 6 and r[2] == "wheel-tick" and r[5] == "1")]
        write_and_run("M2_suppress_wheel", host_rows, mod_g, "WHEEL_SUPPRESSED")
    else:
        # Synthesize a wheel-tick pair on copies if fixture had no arrival wheels
        t0 = next(int(r[gcol["t_us"]]) for r in guest_rows[1:] if r and r[0] == "G" and len(r) == len(g_head))
        mod_h = list(host_rows) + [["E", str(t0), "wheel-tick", "10", "10", "0"], ["E", str(t0 + 50000), "wheel-tick", "13", "13", "1"]]
        mod_g = list(guest_rows) + [["E", str(t0), "wheel-tick", "10", "10", "0"]]
        write_and_run("M2_suppress_wheel", mod_h, mod_g, "WHEEL_SUPPRESSED")

    # M3: Suppress a particle / CombatFx draw on guest
    has_fx = any(r and r[0] == "F" and len(r) >= 17 and r[1] == "H" and r[16] == "1" for r in host_rows[1:])
    if has_fx:
        mod_g = [g_head] + [r for r in guest_rows[1:] if not (r and r[0] == "F" and r[1] == "G")]
        write_and_run("M3_suppress_particle_fx", host_rows, mod_g, "FX_MISSING")
    else:
        cam_g = next((r for r in guest_rows[1:] if r and r[0] == "C" and r[1] == "G" and r[10] == "0"), None)
        if cam_g:
            off_us = int(round((base["alignment"]["global_offset_ms"] or 0.0) * 1000.0))
            t_h = int(cam_g[2]) - off_us
            mod_h = list(host_rows) + [["F", "H", str(t_h), cam_g[3], cam_g[4], "1", "999", "0", "0", cam_g[5], cam_g[6], "0", "256", "256", "4bd2e0", "41f860", "1"]]
            write_and_run("M3_suppress_particle_fx", mod_h, guest_rows, "FX_MISSING")
        else:
            results["M3_suppress_particle_fx"] = {"passed_proof": False, "reason": "no guest camera row"}

    # M4: Delay a swing relative to its body by +250 ms
    mod_g = [g_head]
    delayed_any = False
    for r in guest_rows[1:]:
        nr = list(r)
        if nr and nr[0] == "G" and len(nr) == len(g_head) and int(nr[gcol["src"]]) in (1, 2):
            if float(nr[gcol["attack22c"]]) > 0 or float(nr[gcol["sw218"]]) != 0 or float(nr[gcol["sw21c"]]) != 0:
                delayed_any = True
        mod_g.append(nr)
    if delayed_any:
        # Shift attack22c/sw218/sw21c forward by 15 samples (~250 ms at 60 Hz) per remote track
        by_tr = defaultdict(list)
        for idx, r in enumerate(mod_g[1:], start=1):
            if r and r[0] == "G" and len(r) == len(g_head) and int(r[gcol["src"]]) in (1, 2):
                by_tr[(r[gcol["epoch"]], r[gcol["room"]], r[gcol["id"]], r[gcol["generation"]])].append(idx)
        for idxs in by_tr.values():
            if len(idxs) <= 16:
                continue
            vals = [(mod_g[i][gcol["attack22c"]], mod_g[i][gcol["sw218"]], mod_g[i][gcol["sw21c"]]) for i in idxs]
            for pos_i, i in enumerate(idxs):
                src_p = pos_i - 15
                a22, s218, s21c = vals[src_p] if src_p >= 0 else ("0", "0.00", "0.00")
                mod_g[i][gcol["attack22c"]] = a22
                mod_g[i][gcol["sw218"]] = s218
                mod_g[i][gcol["sw21c"]] = s21c
        write_and_run("M4_delay_swing_vs_body", host_rows, mod_g, "SWING_DELAY_EXCESS")
    else:
        results["M4_delay_swing_vs_body"] = {"passed_proof": False, "reason": "no remote swings in capture"}

    # M5: Swap an occlusion pair (invert draw_order on guest)
    if "draw_order" in gcol:
        mod_g = [g_head]
        for r in guest_rows[1:]:
            nr = list(r)
            if nr and nr[0] == "G" and len(nr) == len(g_head):
                nr[gcol["draw_order"]] = str(10000 - int(nr[gcol["draw_order"]]))
            mod_g.append(nr)
        write_and_run("M5_swap_occlusion_pair", host_rows, mod_g, "OCCLUSION_SWAP")
    else:
        results["M5_swap_occlusion_pair"] = {"passed_proof": False, "reason": "no draw_order column"}

    # M6: Move an old-room effect past a room transition (guest FX room != guest live camera room)
    cam_g = next((r for r in guest_rows[1:] if r and r[0] == "C" and r[1] == "G" and r[10] == "0"), None)
    if cam_g:
        old_room = str((int(cam_g[4]) + 1) % 200)
        mod_g = list(guest_rows) + [["F", "G", cam_g[2], cam_g[3], old_room, "1", "999", "0", "0", cam_g[5], cam_g[6], "0", "256", "256", "000000", "000000", "1"]]
        write_and_run("M6_old_room_fx_leak", host_rows, mod_g, "FX_STALE_ROOM")
    else:
        results["M6_old_room_fx_leak"] = {"passed_proof": False, "reason": "no guest camera row"}

    # M7: Boarded/hidden actor control (must NOT fail when absent on guest; MUST fail when leaked onto guest)
    cam_g = next((r for r in guest_rows[1:] if r and r[0] == "C" and r[1] == "G" and r[10] == "0"), None)
    if cam_g and "boarded" in hcol:
        off_us = int(round((base["alignment"]["global_offset_ms"] or 0.0) * 1000.0))
        sample_h = next((r for r in host_rows[1:] if r and r[0] == "H" and len(r) == len(h_head)), None)
        sample_g = next((r for r in guest_rows[1:] if r and r[0] == "G" and len(r) == len(g_head)), None)
        if sample_h and sample_g:
            synth_h = []
            synth_g = []
            for k in range(10):
                t_g = int(cam_g[2]) + k * 16667
                t_h = t_g - off_us
                hr = list(sample_h)
                hr[hcol["t_us"]] = str(t_h)
                hr[hcol["id"]] = "598"
                hr[hcol["kind"]] = "1"
                hr[hcol["seat"]] = "3"
                hr[hcol["epoch"]] = cam_g[3]
                hr[hcol["room"]] = cam_g[4]
                hr[hcol["generation"]] = "99"
                hr[hcol["x"]] = cam_g[5]
                hr[hcol["y"]] = cam_g[6]
                hr[hcol["boarded"]] = "1"
                hr[hcol["draw_order"]] = "-1"
                synth_h.append(hr)
                gr = list(sample_g)
                gr[gcol["t_us"]] = str(t_g)
                gr[gcol["id"]] = "598"
                gr[gcol["kind"]] = "1"
                gr[gcol["seat"]] = "3"
                gr[gcol["src"]] = "1"
                gr[gcol["epoch"]] = cam_g[3]
                gr[gcol["room"]] = cam_g[4]
                gr[gcol["generation"]] = "99"
                gr[gcol["x"]] = cam_g[5]
                gr[gcol["y"]] = cam_g[6]
                gr[gcol["boarded"]] = "0"
                synth_g.append(gr)
            # Control: boarded actor NOT drawn on guest -> must NOT emit HOST_ONLY_ACTOR or BOARDED_ACTOR_DRAWN
            write_and_run("M7a_boarded_control_hidden", list(host_rows) + synth_h, guest_rows, "BOARDED_ACTOR_DRAWN", expect_pass=True)
            # Leak: boarded actor drawn on guest -> MUST emit BOARDED_ACTOR_DRAWN
            write_and_run("M7b_boarded_actor_leaked", list(host_rows) + synth_h, list(guest_rows) + synth_g, "BOARDED_ACTOR_DRAWN")
    return results


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)

    p_an = sub.add_parser("analyze", help="Analyze host/guest captures and optional net_telemetry.csv")
    p_an.add_argument("--host", required=True)
    p_an.add_argument("--guest", required=True)
    p_an.add_argument("--net-host")
    p_an.add_argument("--net-guest")
    p_an.add_argument("--label", default="audit")
    p_an.add_argument("--strict", action="store_true")
    p_an.add_argument("--expect-casings", action="store_true")
    p_an.add_argument("--expect-pet-cycle", action="store_true")
    p_an.add_argument("--expect-item-cycle", action="store_true")
    p_an.add_argument("--expect-held-sprite", type=int, nargs=2, action="append", default=[])
    p_an.add_argument("--json")

    p_mut = sub.add_parser("prove-mutations", help="Run mutation proofs on copies of a capture")
    p_mut.add_argument("--host", required=True)
    p_mut.add_argument("--guest", required=True)
    p_mut.add_argument("--json")

    args = ap.parse_args()
    if args.cmd == "analyze":
        extra = []
        if args.expect_casings:
            extra.append("--expect-casings")
        if args.expect_pet_cycle:
            extra.append("--expect-pet-cycle")
        if args.expect_item_cycle:
            extra.append("--expect-item-cycle")
        for wid, sp in args.expect_held_sprite:
            extra.extend(["--expect-held-sprite", str(wid), str(sp)])
        rc, out, err, data = run_compare(args.host, args.guest, label=args.label, strict=args.strict, extra_args=extra)
        data["telemetry"] = {
            "host": summarize_net_telemetry(args.net_host),
            "guest": summarize_net_telemetry(args.net_guest),
        }
        print(out)
        if err:
            print("--- strict/check messages ---\n" + err, file=sys.stderr)
        if data["telemetry"]["host"] or data["telemetry"]["guest"]:
            print("-- telemetry")
            print(json.dumps(data["telemetry"], indent=1))
        if args.json:
            Path(args.json).write_text(json.dumps(data, indent=1))
        sys.exit(rc)
    elif args.cmd == "prove-mutations":
        res = prove_mutations(args.host, args.guest)
        print(json.dumps(res, indent=1))
        if args.json:
            Path(args.json).write_text(json.dumps(res, indent=1))
        failed = [k for k, v in res.items() if isinstance(v, dict) and not v.get("passed_proof")]
        if failed or "error" in res:
            sys.exit(f"Mutation proofs failed: {failed or res.get('error')}")


if __name__ == "__main__":
    main()
