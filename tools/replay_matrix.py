"""Replay a contiguous host zombie recording against the native C++ playback headers."""
import argparse
import collections
import csv
import hashlib
import io
import os
from pathlib import Path
import runpy
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def extract(path):
    tracks = collections.defaultdict(dict)
    with path.open(encoding="ascii", newline="") as f:
        for r in csv.reader(f):
            if not r or r[0] != 'H' or r[4] != '2':
                continue
            identity = (r[40], r[41], r[3], r[42])
            tracks[identity][int(r[2])] = (round(4*float(r[7])), round(4*float(r[8])), int(r[26]))
    # Never splice two different actors or interpolate through a missing update.
    best, score = [], 0
    for data in tracks.values():
        current, prior, active = [], -2, 0
        for tick in sorted(data):
            if tick != prior+1:
                current, active = [], 0
            current.append(data[tick])
            active += int(data[tick][2] > 0)
            prior = tick
            if len(current) >= 240 and active > score:
                score, best = active, current
    if not best:
        raise ValueError("No continuous active host track of at least 240 ticks")
    return ''.join('%d,%d,%d\n' % sample for sample in best[:24000]).encode('ascii')


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('host', type=Path)
    ap.add_argument('--zig', type=Path, required=True)
    ap.add_argument('--seconds', type=int, default=180)
    ap.add_argument('--out', type=Path, required=True)
    args = ap.parse_args()
    data = extract(args.host)
    folder = args.out.resolve()
    folder.mkdir(parents=True, exist_ok=True)
    (folder/'track.csv').write_bytes(data)
    exe = folder/'replay-matrix.exe'
    env = dict(os.environ, ZIG_GLOBAL_CACHE_DIR=str(ROOT/'build/zig-cache'),
               ZIG_LOCAL_CACHE_DIR=str(ROOT/'build/zig-local'), SOURCE_DATE_EPOCH='0')
    subprocess.run([args.zig.resolve(), 'c++', '-target', 'x86-windows-gnu', '-O2', '-g0', '-s', '-Wl,--strip-all',
                    '-std=c++17', '-fno-exceptions', '-fno-rtti', '-ffile-prefix-map='+str(ROOT)+'=.',
                    ROOT/'tests/replay_matrix.cpp', '-o', exe], cwd=folder, env=env, check=True)
    # Use the same PE cleanup as the game build even for this QA-only tool.
    runpy.run_path(str(ROOT/'build.py'))['strip_pe_debug_dir'](exe)
    def run():
        return subprocess.run([exe, str(args.seconds)], cwd=folder, input=data, stdout=subprocess.PIPE)
    first = run()
    (folder/'matrix.csv').write_bytes(first.stdout)
    second = run()
    if first.stdout != second.stdout or second.returncode != first.returncode:
        raise RuntimeError("Nondeterministic playback")
    rows = list(csv.DictReader(io.StringIO(first.stdout.decode('ascii'))))
    if len(rows) != 168:
        raise RuntimeError("Incomplete profile matrix")
    print("Reproduced", len(rows), "conditions, SHA-256", hashlib.sha256(first.stdout).hexdigest())
    print("Track", len(data.splitlines()), "samples, SHA-256", hashlib.sha256(data).hexdigest())
    print({k: sum(int(row[k]) for row in rows) for k in list(rows[0])[5:]})
    first.check_returncode()


if __name__ == '__main__':
    main()
