"""Run a single explicitly selected isolated pilot case, never an endurance loop."""
import argparse
import csv
import json
from pathlib import Path
import shutil

if __package__:
    from . import endurance as e
else:
    import endurance as e


def case_config(matrix, name):
    with matrix.open(encoding="utf-8-sig", newline="") as stream:
        rows = [row for row in csv.DictReader(stream) if row["case"] == name]
    if len(rows) != 1:
        raise ValueError("Expected one matching pilot case")
    r = rows[0]
    kind = r["scenario"]
    players, seed, seconds = (int(r[k]) for k in ("players", "seed", "seconds"))
    if kind not in (*e.SCENARIOS, "readiness") or players not in (2, 4):
        raise ValueError("Invalid scenario or player count")
    if not 70 <= seconds <= 900 or not 0 <= seed < 2**31:
        raise ValueError("Invalid duration or seed")
    link = tuple(int(r[k]) for k in ("rtt_ms", "loss_pct", "jitter_ms_per_way"))
    profile = e.PROFILES.index(link)
    if any(r[k] not in ("yes", "no") for k in ("skew", "cap_interval")):
        raise ValueError("Invalid direction or frame cap")
    return kind, players, profile, r["skew"] == "yes", 30 if r["cap_interval"] == "yes" else 60, seed, seconds


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("matrix", type=Path)
    p.add_argument("case")
    p.add_argument("--out", type=Path, required=True)
    p.add_argument("--dry-run", action="store_true")
    p.add_argument('--open-doors', action='store_true', help='Diagnostic only. Open linked doors once at P2 setup.')
    args = p.parse_args()
    config = case_config(args.matrix, args.case)
    if args.open_doors and config[:2] != ('reversals', 2):
        p.error('--open-doors requires a two-seat reversal case')
    print(args.case, config, 'open-door diagnostic' if args.open_doors else 'standard', flush=True)
    if args.dry_run:
        return 0
    build = (e.REPO / "build").resolve()
    lab = build / ("tour/sandbox" if config[0] in ("trip", "trader", "car", "readiness") else "sandbox")
    out = args.out.resolve()
    if out.parent != build or out.exists() or args.out.is_symlink():
        p.error("Use a fresh folder immediately inside build")
    if shutil.disk_usage(build).free < 8 * 1024**3:
        p.error("Low space in sandbox")
    dll, fake = e.digest(e.DLL), e.digest(e.FAKE)
    result = e.launch(lab, out, *config, door_fixture=args.open_doors)
    result.update(case=args.case, dll_sha256=dll, fake_sha256=fake)
    e.inspect(out, result)
    if dll != e.digest(e.DLL) or fake != e.digest(e.FAKE):
        result["issues"].append("build_changed")
    elif not result["exit"] and "missing_log" not in result["issues"]:
        e.playback(out, result)
    (out / "summary.json").write_text(json.dumps(result, indent=2), encoding="utf-8")
    print(args.case, result["issues"] or "captured, review observations separately")
    return int(bool(result["issues"]))


if __name__ == "__main__":
    raise SystemExit(main())
