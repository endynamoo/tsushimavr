#!/usr/bin/env python3
"""Deeper scan analysis: locate the camera view matrix among candidates.

Prints rotating matrices with small translations (camera-relative rendering),
and matrices whose implied camera position sits in the player cluster.
"""

from __future__ import annotations

import argparse
import glob
import math
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
from diff_scans import load, rotation_delta, translation  # noqa: E402


def transpose_apply(m: list[float], v: tuple[float, float, float]) -> tuple[float, float, float]:
    # p = -R^T * t, with R the 3x3 in m (row-major).
    x = -(m[0] * v[0] + m[4] * v[1] + m[8] * v[2])
    y = -(m[1] * v[0] + m[5] * v[1] + m[9] * v[2])
    z = -(m[2] * v[0] + m[6] * v[1] + m[10] * v[2])
    return x, y, z


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("scan_a", nargs="?")
    parser.add_argument("scan_b", nargs="?")
    parser.add_argument("--dir", default=r"C:\Program Files (x86)\Steam\steamapps\common\Ghost of Tsushima DIRECTOR'S CUT")
    args = parser.parse_args()

    if args.scan_a and args.scan_b:
        files = [args.scan_a, args.scan_b]
    else:
        found = sorted(glob.glob(os.path.join(args.dir, "scan_*.txt")), key=os.path.getmtime)
        files = found[-2:]
    print("comparing", files)

    a = load(files[0])
    b = load(files[1])
    rows = []
    for address in a.keys() & b.keys():
        ma = a[address][1]
        mb = b[address][1]
        rotation = rotation_delta(ma, mb)
        if rotation < 8.0:
            continue
        ta = translation(ma)
        tb = translation(mb)
        p = transpose_apply(ma, ta)
        rows.append((rotation, math.dist(ta, tb), address, ta, tb, p, ma, mb))

    print(f"rotating candidates: {len(rows)}")

    small = [r for r in rows if max(abs(x) for x in r[3]) < 100 and max(abs(x) for x in r[4]) < 100]
    print(f"\nsmall-translation candidates: {len(small)}")
    for rotation, move, address, ta, tb, p, _ma, _mb in sorted(small, key=lambda r: -r[0])[:20]:
        print(f"  0x{address:X} rot={rotation:6.1f} move={move:7.1f} tA={tuple(round(x, 2) for x in ta)}")

    # Player-cluster filter: use the median translation of the top rotating set as
    # a guess for the world position, then keep matrices whose implied camera
    # position lands within 50 m of it.
    if rows:
        xs = sorted(r[3][0] for r in rows)
        ys = sorted(r[3][1] for r in rows)
        zs = sorted(r[3][2] for r in rows)
        cx, cy, cz = xs[len(xs) // 2], ys[len(ys) // 2], zs[len(zs) // 2]
        print(f"\nmedian translation cluster: ({cx:.0f}, {cy:.0f}, {cz:.0f})")

        near = []
        for row in rows:
            rotation, move, address, ta, tb, p, ma, mb = row
            if math.dist(p, (cx, cy, cz)) < 3000:
                near.append((rotation, move, address, ta, p))
        print(f"camera-position-near-cluster candidates: {len(near)}")
        for rotation, move, address, ta, p in sorted(near, key=lambda r: -r[0])[:20]:
            print(f"  0x{address:X} rot={rotation:6.1f} move={move:7.1f} "
                  f"tA={tuple(round(x, 1) for x in ta)} p={tuple(round(x, 1) for x in p)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
