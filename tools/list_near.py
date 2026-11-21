#!/usr/bin/env python3
"""List scan candidates whose translation is near a world point."""

from __future__ import annotations

import argparse
import glob
import math
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
from diff_scans import load, translation  # noqa: E402


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("scan", nargs="?")
    parser.add_argument("--dir", default=r"C:\Program Files (x86)\Steam\steamapps\common\Ghost of Tsushima DIRECTOR'S CUT")
    parser.add_argument("--point", required=True, help="x,y,z")
    parser.add_argument("--radius", type=float, default=300.0)
    args = parser.parse_args()

    path = args.scan
    if not path:
        found = sorted(glob.glob(os.path.join(args.dir, "scan_*.txt")), key=os.path.getmtime)
        path = found[-1]
    point = tuple(float(v) for v in args.point.split(","))
    scan = load(path)
    print(f"{path}: {len(scan)} candidates; point={point} radius={args.radius}")

    rows = []
    for address, (_module, m) in scan.items():
        t = translation(m)
        distance = math.dist(t, point)
        if distance <= args.radius:
            rows.append((distance, address, t, m))
    rows.sort(key=lambda r: r[0])
    print(f"near: {len(rows)}")
    for distance, address, t, m in rows[:60]:
        print(f"0x{address:X} dist={distance:7.2f} t=({t[0]:.1f},{t[1]:.1f},{t[2]:.1f})")
        for i in range(3):
            print("   " + " ".join(f"{v: .4f}" for v in m[i * 4:(i + 1) * 4]))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
