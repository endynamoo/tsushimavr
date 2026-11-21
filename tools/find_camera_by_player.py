#!/usr/bin/env python3
"""Find the camera view matrix by testing where candidates put the player.

A view matrix maps the player's world position to a point in front of the
camera, roughly (0, -1.5, -3) m in view space. World/object matrices do not.

Usage:
  python tools/find_camera_by_player.py scan_xxx.txt [--player X,Y,Z]
"""

from __future__ import annotations

import argparse
import collections
import glob
import math
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
from diff_scans import load, translation  # noqa: E402


def layout(m: list[float]) -> str:
    if abs(m[3]) + abs(m[7]) + abs(m[11]) < 1e-4 and abs(m[15] - 1.0) < 1e-3:
        return "row"
    return "col"


def apply(m: list[float], p: tuple[float, float, float]) -> tuple[float, float, float]:
    if layout(m) == "row":
        x = m[0] * p[0] + m[1] * p[1] + m[2] * p[2] + m[12]
        y = m[4] * p[0] + m[5] * p[1] + m[6] * p[2] + m[13]
        z = m[8] * p[0] + m[9] * p[1] + m[10] * p[2] + m[14]
    else:
        x = m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[3]
        y = m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[7]
        z = m[2] * p[0] + m[6] * p[1] + m[10] * p[2] + m[11]
    return x, y, z


def apply_inverse(m: list[float], p: tuple[float, float, float]) -> tuple[float, float, float]:
    # Inverse of an orthonormal affine: R^T * (p - t).
    t = translation(m)
    d = (p[0] - t[0], p[1] - t[1], p[2] - t[2])
    if layout(m) == "row":
        x = m[0] * d[0] + m[4] * d[1] + m[8] * d[2]
        y = m[1] * d[0] + m[5] * d[1] + m[9] * d[2]
        z = m[2] * d[0] + m[6] * d[1] + m[10] * d[2]
    else:
        x = m[0] * d[0] + m[1] * d[1] + m[2] * d[2]
        y = m[4] * d[0] + m[5] * d[1] + m[6] * d[2]
        z = m[8] * d[0] + m[9] * d[1] + m[10] * d[2]
    return x, y, z


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("scan", nargs="?")
    parser.add_argument("--dir", default=r"C:\Program Files (x86)\Steam\steamapps\common\Ghost of Tsushima DIRECTOR'S CUT")
    parser.add_argument("--player", default="")
    args = parser.parse_args()

    path = args.scan
    if not path:
        found = sorted(glob.glob(os.path.join(args.dir, "scan_*.txt")), key=os.path.getmtime)
        path = found[-1]
    scan = load(path)
    print(f"{path}: {len(scan)} candidates")

    triples = []
    for _address, (_module, m) in scan.items():
        triples.append(translation(m))

    buckets: dict[tuple[int, int, int], list[tuple[float, float, float]]] = collections.defaultdict(list)
    for t in triples:
        if max(abs(v) for v in t) < 1.0:
            continue
        key = (round(t[0] / 1000), round(t[1] / 1000), round(t[2] / 1000))
        buckets[key].append(t)
    if args.player:
        player = tuple(float(v) for v in args.player.split(","))
        print(f"player from argument: {player}")
    else:
        key, values = max(buckets.items(), key=lambda kv: len(kv[1]))
        player = (
            sum(v[0] for v in values) / len(values),
            sum(v[1] for v in values) / len(values),
            sum(v[2] for v in values) / len(values),
        )
        print(f"player cluster {key} ({len(values)} matrices): "
              f"({player[0]:.0f}, {player[1]:.0f}, {player[2]:.0f})")

    target = (0.0, -1.5, -3.0)
    rows = []
    for address, (module, m) in scan.items():
        q_view = apply(m, player)
        q_world = apply_inverse(m, player)
        d_view = math.dist(q_view, target)
        d_world = math.dist(q_world, target)
        if d_view <= d_world:
            rows.append((d_view, "view", address, module, q_view, m))
        else:
            rows.append((d_world, "world", address, module, q_world, m))

    rows.sort(key=lambda r: r[0])
    print("\ncandidates putting the player at the camera's forward offset:")
    for distance, kind, address, module, q, m in rows[:25]:
        t = translation(m)
        print(f"  0x{address:X} {module} [{kind}] dist={distance:8.2f} "
              f"q=({q[0]:8.2f},{q[1]:8.2f},{q[2]:8.2f}) "
              f"t=({t[0]:.0f},{t[1]:.0f},{t[2]:.0f})")
        if distance < 5.0:
            for i in range(4):
                print("      " + " ".join(f"{v: .4f}" for v in m[i * 4:(i + 1) * 4]))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
