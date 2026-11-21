#!/usr/bin/env python3
"""Find camera-like matrices in a TsushimaVR constant-buffer dump.

Usage:
  python tools/analyze_cbv.py path/to/tsushimavr_cbv.bin [--top 40] [--min-score 5]

The dump is a sequence of fixed-size records written by the probe:
  header: "TSVCBV1\\0", u32 version, u32 recordSize, u32 sampleBytes, u32 reserved
  record: u64 frame, u64 key, u64 tickMs, u32 hash, u32 size, u8 data[256]

`key` is either a GPU VA (root CBV) or 0x8000000000000000 | (root << 32) | offset
(inline root constants).
"""

from __future__ import annotations

import argparse
import math
import struct
import sys
from collections import defaultdict

HEADER = struct.Struct("<8sIIII")
RECORD = struct.Struct("<QQQII256s")


def is_finite(x: float) -> bool:
    return math.isfinite(x) and abs(x) < 1e9


def matrix_score(values: list[float]) -> float:
    """Score how much a 16-float block looks like a 4x4 transform."""
    if not all(is_finite(v) for v in values):
        return -1.0
    if max(abs(v) for v in values) < 1e-6:
        return -1.0

    def score_rows(m: list[list[float]]) -> float:
        s = 0.0
        for i in range(3):
            n = math.sqrt(sum(m[j][i] * m[j][i] for j in range(3)))
            s += max(0.0, 1.0 - abs(n - 1.0) * 4.0)
        for i in range(3):
            for j in range(i + 1, 3):
                dot = sum(m[i][k] * m[j][k] for k in range(3))
                s += max(0.0, 1.0 - abs(dot) * 8.0)
        if (abs(m[3][0]) < 1e-4 and abs(m[3][1]) < 1e-4 and abs(m[3][2]) < 1e-4
                and abs(m[3][3] - 1.0) < 1e-3):
            s += 2.0
        if abs(m[3][3]) < 1e-3 and abs(abs(m[2][3]) - 1.0) < 1e-2:
            s += 2.0
        return s

    rows = [values[i * 4:(i + 1) * 4] for i in range(4)]
    cols = [[rows[j][i] for j in range(4)] for i in range(4)]
    return max(score_rows(rows), score_rows(cols))


def parse(path: str):
    with open(path, "rb") as f:
        header = HEADER.unpack(f.read(HEADER.size))
        magic, version, record_size, sample_bytes, _ = header
        if magic.rstrip(b"\0") != b"TSVCBV1" or record_size != RECORD.size:
            raise SystemExit(f"unexpected header: {header}")
        print(f"dump: {path}  version={version}  record={record_size}  "
              f"sample={sample_bytes}")
        while True:
            chunk = f.read(RECORD.size)
            if len(chunk) < RECORD.size:
                break
            frame, key, tick, digest, size, data = RECORD.unpack(chunk)
            if size > len(data):
                continue
            yield frame, key, tick, digest, data[:size]


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("dump")
    parser.add_argument("--top", type=int, default=40)
    parser.add_argument("--min-score", type=float, default=5.0)
    args = parser.parse_args()

    # (key, byte offset) -> [count, best score, values, frames]
    hits: dict[tuple[int, int], list] = defaultdict(lambda: [0, 0.0, None, []])
    records = 0
    keys = set()

    for frame, key, _tick, _digest, data in parse(args.dump):
        records += 1
        keys.add(key)
        size = len(data)
        if size < 64:
            continue
        for offset in range(0, size - 63, 4):
            values = list(struct.unpack_from("<16f", data, offset))
            score = matrix_score(values)
            if score < args.min_score:
                continue
            entry = hits[(key, offset)]
            entry[0] += 1
            if score > entry[1]:
                entry[1] = score
                entry[2] = values
            if len(entry[3]) < 64:
                entry[3].append(values)

    print(f"records={records}  distinct keys={len(keys)}  candidates={len(hits)}")
    if not hits:
        return 0

    def label(key: int) -> str:
        if key & 0x8000000000000000:
            return f"root32 root={(key >> 32) & 0x7FFFFFFF} off={key & 0xFFFFFFFF}"
        return f"cbv va=0x{key:016X}"

    ranked = sorted(hits.items(), key=lambda kv: (kv[1][0] * kv[1][1]), reverse=True)
    for (key, offset), (count, best, sample, frames) in ranked[:args.top]:
        print(f"\n{label(key)}  offset={offset}  count={count}  score={best:.2f}")
        if sample:
            for row in range(4):
                print("   " + "  ".join(f"{v: .4f}" for v in sample[row * 4:(row + 1) * 4]))
        # variability of the last column (typical camera translation)
        if len(frames) > 1:
            for col in range(4):
                vals = [f[col] for f in frames if is_finite(f[col])]
                if vals and (max(vals) - min(vals)) > 1e-3:
                    print(f"   col{col} range: {min(vals): .4f} .. {max(vals): .4f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
