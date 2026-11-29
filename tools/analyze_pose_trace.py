"""Measure camera-to-Present latency from pose_trace.bin.

    python tools/analyze_pose_trace.py <pose_trace.bin>
    python tools/analyze_pose_trace.py --self-test

Record with pose_trace.txt while turning your head steadily left and right.

When the camera turns left, the image moves right. The column strip of each
captured image gives its sideways shift since the previous one; the camera
records give how far each update turned. The right pairing is the one whose
turns explain the shifts. Two pairings are compared:

  count  image -> the newest update at Present time, minus L (the presented-frame
         counter used by the mod behaves like this, so it inherits its jitter)
  fifo   image n -> update n + constant (strict order, immune to timing jitter)
"""
import bisect
import math
import struct
import sys

import numpy as np

STRIP = 512
RECORD = struct.Struct('<IIqQQ8f')


def load(path):
    with open(path, 'rb') as f:
        data = f.read()
    if data[:8] != b'TSVPOSE1':
        sys.exit('not a pose trace')
    freq, = struct.unpack_from('<q', data, 8)
    pos, cams, presents, strips = 16, [], [], {}
    while pos + RECORD.size <= len(data):
        kind, tid, qpc, a, b, *v = RECORD.unpack_from(data, pos)
        pos += RECORD.size
        if kind == 1:
            cams.append((qpc / freq, tid, a, b, math.atan2(v[1], v[0])))
        elif kind == 2:
            presents.append((qpc / freq, tid, a, b, v[0], v[1]))
        elif kind == 3:
            if pos + STRIP * 2 > len(data):
                break
            strips[a] = np.frombuffer(data, '<u2', STRIP, pos).astype(float)
            pos += STRIP * 2
        else:
            sys.exit(f'corrupt record type {kind} at {pos}')
    return cams, presents, strips


def shift(a, b, limit=60):
    """Pixels b moved right relative to a (subpixel), or None if unreliable."""
    a, b = np.gradient(a), np.gradient(b)
    if a.std() < 5 or b.std() < 5:
        return None
    core = a[limit:-limit]
    core = (core - core.mean()) / (core.std() + 1e-9)
    n = len(core)
    scores = []
    for s in range(-limit, limit + 1):
        w = b[limit + s:limit + s + n]
        scores.append(float(np.dot(core, w - w.mean()) / (n * (w.std() + 1e-9))))
    k = int(np.argmax(scores))
    if scores[k] < 0.6 or k in (0, len(scores) - 1):
        return None
    l, c, r = scores[k - 1:k + 2]
    d = l - 2 * c + r
    return k - limit + (0.5 * (l - r) / d if abs(d) > 1e-12 else 0.0)


def wrap(x):
    return (x + math.pi) % (2 * math.pi) - math.pi


def analyze(cams, presents, strips, verbose=True):
    say = print if verbose else (lambda *a, **k: None)
    cams = sorted(cams, key=lambda c: c[2])
    presents = sorted(presents, key=lambda p: p[2])
    if len(cams) < 100 or len(presents) < 100:
        say(f'too little data: {len(cams)} camera updates, {len(presents)} presents')
        return None
    times = [c[0] for c in cams]
    yaw = [c[4] for c in cams]
    span = presents[-1][0] - presents[0][0]
    say(f'{span:.1f} s: {len(cams)} camera updates ({len(cams) / span:.1f}/s), '
        f'{len(presents)} captured presents ({len(presents) / span:.1f}/s), '
        f'{len(strips)} strips')
    say('camera threads', sorted({c[1] for c in cams}),
        ' present threads', sorted({p[1] for p in presents}))
    gaps = sum(1 for x, y in zip(presents, presents[1:]) if y[3] != x[3] + 1)
    say(f'presents not captured back to back: {gaps}')

    # Updates seen between consecutive presents; anything but 1 is pairing jitter.
    newest = [bisect.bisect_right(times, p[0]) - 1 for p in presents]
    steps = np.diff(newest)
    values, counts = np.unique(steps, return_counts=True)
    say('updates between presents:', {int(v): int(c) for v, c in zip(values, counts)})
    same_label = sum(1 for x, y in zip(cams, cams[1:]) if x[3] == y[3])
    skipped = sum(1 for x, y in zip(cams, cams[1:]) if y[3] > x[3] + 1)
    say(f'presented-frame labels: {same_label} updates share a label (overwritten), '
        f'{skipped} labels skipped, of {len(cams)}')

    # Image motion, as a camera turn (radians, left positive).
    moves = []
    for i in range(1, len(presents)):
        p, q = presents[i - 1], presents[i]
        if q[3] != p[3] + 1 or p[2] not in strips or q[2] not in strips or q[4] <= 0:
            continue
        s = shift(strips[p[2]], strips[q[2]])
        if s is not None:
            # One image pixel at the centre spans 2 * tanH / width radians.
            moves.append((i, s * 2 * q[4] / q[5]))
    say(f'usable image shifts: {len(moves)}')
    if len(moves) < 60:
        say('not enough image motion or texture; turn your head facing detailed scenery')
        return None

    index = np.array([m[0] for m in moves])
    seen = np.array([m[1] for m in moves])
    results = []

    def score(name, parameter, pair):
        x, y = [], []
        for i, turn in zip(index, seen):
            a, b = pair(i - 1), pair(i)
            if 0 <= a < len(yaw) and 0 <= b < len(yaw):
                x.append(wrap(yaw[b] - yaw[a]))
                y.append(turn)
        x, y = np.array(x), np.array(y)
        if len(x) < 60 or x.std() < 1e-6:
            return
        results.append((float(np.corrcoef(x, y)[0, 1]), name, parameter,
                        math.degrees(float(np.sqrt(np.mean((x - y) ** 2)))),
                        float(np.polyfit(x, y, 1)[0])))

    for lag in range(0, 9):
        score('count', lag, lambda i, lag=lag: newest[i] - lag)
    offset = int(round(float(np.median([n - i for i, n in enumerate(newest)]))))
    for lag in range(0, 9):
        score('fifo', lag, lambda i, lag=lag: i + offset - lag)

    results.sort(reverse=True)
    say('\npairing  lag  correlation  error(deg/frame)  slope (1 = exact)')
    for corr, name, lag, rms, slope in results[:8]:
        say(f'{name:7s}  {lag:3d}  {corr:11.4f}  {rms:16.4f}  {slope:5.2f}')
    return results


def self_test():
    """Known answer: 2 frames late, one update per frame, jittered Present times."""
    rng = np.random.default_rng(1)
    scene = np.convolve(rng.normal(size=8000), np.ones(5) / 5, 'same') * 400 + 2000
    fps, lag, tan_h, width = 140.0, 2, 2.538, 2560.0
    n = 1200
    t = np.arange(n) / fps
    # Head poses arrive at 72 Hz, so the game's yaw changes in uneven steps.
    yaw = 0.35 * np.sin(2 * math.pi * 0.5 * np.floor(t * 72) / 72)
    cams = [(t[i], 11, i + 1, 0, yaw[i]) for i in range(n)]
    presents, strips = [], {}
    for k in range(n - lag):
        # Present of update k happens about `lag` frames later, +-0.6 frame.
        when = t[k] + (lag + 0.5) / fps + rng.uniform(-0.6, 0.6) / fps
        presents.append((when, 22, k + 1, k + 100, tan_h, width))
        centre = 4000 - yaw[k] * width / (2 * tan_h)
        xs = centre + np.arange(STRIP) - STRIP / 2
        strips[k + 1] = np.interp(xs, np.arange(8000), scene) + rng.normal(size=STRIP) * 3
    results = analyze(cams, presents, strips)
    best = results[0]
    best_count = max(r for r in results if r[1] == 'count')
    ok = (best[1] == 'fifo' and best[2] == lag and best[0] > 0.98 and
          0.95 < best[4] < 1.05 and best_count[0] < best[0] - 0.02)
    print('\nself-test', 'PASSED' if ok else 'FAILED')
    return 0 if ok else 1


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    if sys.argv[1] == '--self-test':
        sys.exit(self_test())
    analyze(*load(sys.argv[1]))
