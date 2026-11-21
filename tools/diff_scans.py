#!/usr/bin/env python3
"""Diff two TsushimaVR memory scans to find the camera view matrix.

Usage:
  python tools/diff_scans.py scan_1.txt scan_2.txt [--top 40]

Each scan line: address|module|m0|...|m15
Addresses present in both scans are scored by how much the 3x3 basis rotated
and how much the translation moved. The camera view matrix should rotate with
the player's turn while its translation moves only slightly (or not at all).
"""

from __future__ import annotations

import argparse
import math
import sys


def load(path: str) -> dict[int, tuple[str, list[float]]]:
    out: dict[int, tuple[str, list[float]]] = {}
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            parts = line.strip().split("|")
            if len(parts) != 18:
                continue
            try:
                address = int(parts[0], 16)
                values = [float(v) for v in parts[2:]]
            except ValueError:
                continue
            if len(values) != 16:
                continue
            out[address] = (parts[1], values)
    return out


def translation(m: list[float]) -> tuple[float, float, float]:
    # Row-major affine: last column (m3, m7, m11) is zero, translation m12..m14.
    # Column-major affine: last row (m12..m14) is zero, translation m3,m7,m11.
    if abs(m[3]) + abs(m[7]) + abs(m[11]) < 1e-4 and abs(m[15] - 1.0) < 1e-3:
        return m[12], m[13], m[14]
    return m[3], m[7], m[11]


def rotation_delta(a: list[float], b: list[float]) -> float:
    # Angle of R_a^T R_b using the trace of the 3x3 product. Normalize the basis
    # first: scaled matrices (normal matrices, UI) otherwise produce false angles.
    def normalized(m: list[float]) -> list[float]:
        rows = [m[0:3], m[4:7], m[8:11]]
        out = []
        for row in rows:
            n = math.sqrt(sum(v * v for v in row)) or 1.0
            out.extend(v / n for v in row)
        return out

    na = normalized(a)
    nb = normalized(b)

    def r(m: list[float], i: int, j: int) -> float:
        return m[i * 3 + j]

    trace = 0.0
    for i in range(3):
        for k in range(3):
            trace += r(na, k, i) * r(nb, k, i)
    cos_angle = max(-1.0, min(1.0, (trace - 1.0) * 0.5))
    return math.degrees(math.acos(cos_angle))


def unit_basis(m: list[float], tolerance: float = 0.01) -> bool:
    rows = [m[0:3], m[4:7], m[8:11]]
    for row in rows:
        n = math.sqrt(sum(v * v for v in row))
        if abs(n - 1.0) > tolerance:
            return False
    return True


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("scan_a")
    parser.add_argument("scan_b")
    parser.add_argument("--top", type=int, default=40)
    parser.add_argument("--min-rotation", type=float, default=8.0)
    args = parser.parse_args()

    a = load(args.scan_a)
    b = load(args.scan_b)
    print(f"{args.scan_a}: {len(a)} candidates")
    print(f"{args.scan_b}: {len(b)} candidates")

    rows = []
    for address in a.keys() & b.keys():
        module_a, ma = a[address]
        _module_b, mb = b[address]
        if not unit_basis(ma) or not unit_basis(mb):
            continue
        rotation = rotation_delta(ma, mb)
        if rotation < args.min_rotation:
            continue
        ta = translation(ma)
        tb = translation(mb)
        move = math.dist(ta, tb)
        rows.append((rotation, move, address, module_a, ma, mb))

    # Prefer big rotation with small translation (standing turn), then big moves.
    rows.sort(key=lambda row: (row[0] - row[1] * 0.5), reverse=True)
    print(f"common addresses with rotation >= {args.min_rotation:g} deg: {len(rows)}")
    for rotation, move, address, module, ma, mb in rows[:args.top]:
        print(f"\n0x{address:X} {module}  rotation={rotation:6.2f} deg  translation_move={move:.3f}")
        for i in range(4):
            print("  A " + " ".join(f"{v: .4f}" for v in ma[i * 4:(i + 1) * 4]))
        for i in range(4):
            print("  B " + " ".join(f"{v: .4f}" for v in mb[i * 4:(i + 1) * 4]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
