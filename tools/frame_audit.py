"""Check consecutive bench images for alternating light, independent of grain.

Run on a directory with shot_pN_bNNNN_TICK.bmp captures from one process
per seat. Uses Pillow only when reading captures. Inspect flagged frames to
distinguish legitimate effects (e.g. lightning) from lighting state errors.
"""
import json
import re
import sys
from pathlib import Path


def analyze(samples):
    """Each sample is (frame index, monotonic milliseconds, block luma bytes)."""
    prev = []
    peaks, runs = [], []
    frames = skipped = 0
    for index, tick, pixels in samples:
        if prev and (index != prev[-1][0]+1 or tick < prev[-1][1] or
                     tick-prev[-1][1] > 80 or len(prev[-1][2]) != len(pixels)):
            skipped += 1
            prev = []
        if not pixels:
            raise ValueError('Empty frame')
        frames += 1
        if len(prev) == 2:
            (a, _, first), (b, time, middle) = prev
            # Local peaks with similar neighbours. A single clean scene
            # cut has no reversal. Opposite movements cancel in the mean.
            delta = 0
            for x, y, z in zip(first, middle, pixels):
                gap = abs(x-z)
                if y > max(x, z)+gap:
                    delta += y-max(x, z)-gap
                elif y < min(x, z)-gap:
                    delta -= min(x, z)-gap-y
            score = round(delta/len(pixels), 3)
            if abs(score) >= 1:
                if peaks and peaks[-1][0]+1 == b and peaks[-1][2]*score < 0:
                    runs[-1][1] = b
                else:
                    runs.append([b, b])
                peaks.append((b, time, score))
        prev = prev[-1:] + [(index, tick, pixels)]
    return dict(frames=frames, gaps=skipped, peaks=len(peaks),
                alternating_runs=[r for r in runs if r[1]-r[0] >= 2],
                strongest=sorted(peaks, key=lambda p: -abs(p[2]))[:10])


def images(directory, seat):
    from PIL import Image
    for path in sorted(directory.glob(f'shot_p{seat}_b*.bmp')):
        match = re.fullmatch(r'shot_p[1-4]_b(\d{4})_(\d+)\.bmp', path.name)
        if not match:
            continue
        with Image.open(path) as image:
            frame = image.convert('L').resize((64, 36), Image.Resampling.BOX)
            yield int(match[1]), int(match[2]), frame.crop((0, 3, 64, 34)).tobytes()


if __name__ == '__main__':
    directory = Path(sys.argv[1])
    result = {i: r for i in range(1, 5) if (r := analyze(images(directory, i)))['frames']}
    if not result or any(r['frames'] < 3 for r in result.values()):
        raise SystemExit('Need at least three consecutive frames per recording')
    print(json.dumps(result, indent=2))
