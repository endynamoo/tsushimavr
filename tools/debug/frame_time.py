#!/usr/bin/env python3
"""Where the time of a bout went (docs/FRAME-TIME.md), from its tsushimavr.log.

    python tools/debug/frame_time.py <log> [<log> ...]

Per log: the pairs a second and what held them back (`sync stereo: B13 10 s:`), the game's image
rate against the headset's loop rate (`xr starve:`, `game: present fps=`), what the eyes' drawing
did (`xr eyes: 10 s:`) and the `frame time:` lines. Two logs side by side are a before and an after
only when the place, the view and the settings were the same.
"""
import re
import statistics
import sys


def med(values):
    return statistics.median(values) if values else float("nan")


def read(path):
    pairs, gpu, bound = [], [], {}
    presents, loops, eyes, ours, last = [], [], [], [], {}
    tick = None
    for line in open(path, encoding="utf-8", errors="replace"):
        stamp = re.match(r"\[(\d+):(\d+):([\d.]+)\] ", line)
        if not stamp:
            continue
        t = int(stamp[1]) * 3600 + int(stamp[2]) * 60 + float(stamp[3])
        m = re.search(r"B13 10 s: (\d+) ticks with a second render: a pair every ([\d.]+) ms.*?first half "
                      r"\(simulation \+ left eye\) ([\d.]+) ms, second render ([\d.]+)", line)
        if m:
            tick = (int(m[1]), float(m[2]), float(m[3]), float(m[4]))
            b = re.search(r"ran for (\d+)% of the first half and (\d+)% of the second", line)
            step = re.search(r"42 renderables ([\d.]+)", line)
            pairs.append(tick + ((int(b[1]), int(b[2])) if b else (None, None)) +
                         (float(step[1]) if step else None,))
            continue
        m = re.search(r"behind at (\d+)%.*?took ([\d.]+) ms a left image \(\d+\) and ([\d.]+) ms a right image "
                      r"\(\d+\).*held back by ([^(\n]+)", line)
        if m and tick and tick[0]:
            gpu.append((float(m[2]), float(m[3])))
            bound[m[4].strip()] = bound.get(m[4].strip(), 0) + 1
            continue
        m = re.search(r"game: present fps=([\d.]+)", line)
        if m:
            presents.append((t, float(m[1])))
            continue
        m = re.search(r"xr starve: (\d+) loops", line)
        if m:
            loops.append((t, int(m[1])))
            continue
        m = re.search(r"xr eyes: 10 s: ([\d.]+) headset frames/s, the eyes drawn in ([\d.]+)", line)
        if m:
            eyes.append((float(m[1]), float(m[2])))
            continue
        m = re.search(r"eyes and HUD ([\d.]+) lists/s, ([\d.]+) ms each.*?present ([\d.]+) lists/s, ([\d.]+) ms each", line)
        if m:
            ours.append(tuple(float(v) for v in m.groups()))
            continue
        m = re.search(r"\] (frame time: (?:10 s: threads|lists: a pair|lists: the longest))", line)
        if m:
            last[m[1]] = line.strip()
    return pairs, gpu, bound, presents, loops, eyes, ours, last


def rate_by_loops(presents, loops):
    """The game's images a second in the seconds the headset ran at each rate."""
    table = {}
    for t, n in loops:
        near = [(1 - abs(tp - t), p) for tp, p in presents if abs(tp - t) < 1]
        if near:
            table.setdefault(n // 10 * 10, []).append(sum(w * p for w, p in near) / sum(w for w, _ in near))
    return table


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 1
    for path in sys.argv[1:]:
        pairs, gpu, bound, presents, loops, eyes, ours, last = read(path)
        real = [p for p in pairs if p[0] > 150]
        print(path)
        if real:
            ms = med([p[1] for p in real])
            print("  %d windows of native stereo: a pair every %.1f ms (%.1f a second); the game's thread %.1f + %.1f ms, "
                  "step 42 %.1f" % (len(real), ms, 1000 / ms, med([p[2] for p in real]), med([p[3] for p in real]),
                                    med([p[6] for p in real if p[6] is not None])))
            busy = [p for p in real if p[4] is not None]
            if busy:
                print("  the game's thread ran for %.0f%% of the first half and %.0f%% of the second render" %
                      (med([p[4] for p in busy]), med([p[5] for p in busy])))
        if gpu:
            print("  the GPU: %.1f ms a left image, %.1f ms a right one; held back by %s" %
                  (med([g[0] for g in gpu]), med([g[1] for g in gpu]),
                   ", ".join("%s (%d)" % kv for kv in sorted(bound.items(), key=lambda kv: -kv[1]))))
        for rate, values in sorted(rate_by_loops(presents, loops).items()):
            if len(values) >= 5:
                print("  the headset's loop at %d to %d a second: the game made %.1f images a second (%d s)" %
                      (rate, rate + 9, med(values), len(values)))
        if eyes:
            print("  the eyes: %.1f headset frames a second, drawn in %.1f" % (med([e[0] for e in eyes]), med([e[1] for e in eyes])))
        if ours:
            print("  the GPU on the mod's lists: the eyes %.1f a second of %.3f ms, the captures %.1f a second of %.3f ms" %
                  tuple(med([o[i] for o in ours]) for i in range(4)))
        for line in last.values():
            print("  last: " + line)
    return 0


if __name__ == "__main__":
    sys.exit(main())
