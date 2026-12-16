"""Independent, anonymous timing witness for disposable local game sessions."""
import csv
from itertools import chain
import time
import threading
from contextlib import contextmanager


@contextmanager
def witness(folder):
    """Use the same Windows performance counter as the game.

    Record an independent wake interval, not a claim about why a thread paused.
    Keep memory bounded even if the test runner stops responding.
    """
    stop = threading.Event()
    samples = []

    def watch():
        while not stop.is_set() and len(samples) < 180000:
            samples.append(time.perf_counter_ns() // 1000)
            stop.wait(.04)

    worker = threading.Thread(target=watch, daemon=True)
    worker.start()
    try:
        yield
    finally:
        stop.set()
        worker.join(timeout=2)
        if not worker.is_alive():
            try:
                with (folder / 'timing.csv').open('x', newline='') as stream:
                    writer = csv.writer(stream)
                    writer.writerow(['qpc_us'])
                    writer.writerows((sample,) for sample in samples)
            except OSError:
                pass  # Always retain the main game evidence.


def intervals(stamps, minimum):
    previous = None
    for current in stamps:
        if previous is not None:
            if current <= previous:
                continue
            if current - previous >= minimum:
                yield previous, current
        previous = current


def common(tracks, minimum):
    """Intersect intervals on every seat. Do not combine disjoint stalls."""
    if not tracks or any(not track for track in tracks):
        return
    cursors = list(map(iter, tracks))
    active = [next(cursor) for cursor in cursors]
    while True:
        start = max(a for a, _ in active)
        end = min(b for _, b in active)
        if end - start >= minimum:
            yield start, end
        for i, (_, stop) in enumerate(active):
            if stop == end:
                active[i] = next(cursors[i], None)
                if active[i] is None:
                    return


def review(folder, players, threshold_ms=100):
    """Cross-seat event gaps are review signals, not evidence of packet loss."""
    if not 2 <= players <= 4 or threshold_ms < 50:
        raise ValueError('Invalid timing review parameters')
    limit = threshold_ms * 1000
    tracks = []
    for seat in range(1, players + 1):
        path = folder / f'anim_log_p{seat}.csv'
        if not path.is_file():
            return {'available': False}
        with path.open('rb') as stream:
            times = (line.split(b',', 2)[1] for line in stream if line.startswith(b'E,'))
            stamps = (int(v) for v in times if v.isdigit() and len(v) <= 20)
            first = next(stamps, None)
            if first is None:
                return {'available': False}
            second = next((v for v in stamps if v > first), None)
            if second is None:
                return {'available': False}
            tracks.append(list(intervals(chain((first, second), stamps), limit)))

    clock = folder / 'timing.csv'
    samples = []
    if clock.is_file():
        with clock.open(newline='') as stream:
            samples = [int(row['qpc_us']) for row in csv.DictReader(stream) if (row.get('qpc_us') or '').isdigit()]
    pauses = []
    for start, end in common(tracks, limit):
        duration = None
        if samples and samples[0] <= start and end <= samples[-1]:
            duration = max((b-a for a, b in zip(samples, samples[1:]) if b > start and a < end), default=0)/1000
        pauses.append(dict(start_us=start, duration_ms=(end-start)/1000, witness_max_ms=duration))
    return dict(available=True, threshold_ms=threshold_ms, samples=len(samples),
                count=len(pauses), largest=sorted(pauses, key=lambda p: -p['duration_ms'])[:10])
