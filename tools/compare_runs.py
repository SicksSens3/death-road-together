# Compares two runs' fingerprints, frame by frame: the determinism test.
#   python tools/compare_runs.py runs/a.log runs/b.log [state|picture]
import re, sys

# what to compare: "watch" (watched addresses, default), "state" (hash of all static data: only for runs
# of the same process layout) or "picture" (only valid if no window covered the game)
what = sys.argv[3] if len(sys.argv) > 3 else "watch"

def fingerprints(path):
    return {int(f): h for f, h in re.findall(what + r" @ frame (\d+): (.+)", open(path, encoding="utf-8").read())}

a, b = fingerprints(sys.argv[1]), fingerprints(sys.argv[2])
common = sorted(set(a) & set(b))
if not common:
    sys.exit("no frames in common")
first_diff = next((f for f in common if a[f] != b[f]), None)
same = sum(a[f] == b[f] for f in common)
print(f"{what}: {len(common)} fingerprints compared (frames {common[0]}..{common[-1]}): {same} identical")
if first_diff is None:
    print("DETERMINISTIC: every fingerprint matches")
else:
    last_same = max((f for f in common if f < first_diff), default=None)
    print(f"DIVERGED: first difference at frame {first_diff} (last match: {last_same})")
