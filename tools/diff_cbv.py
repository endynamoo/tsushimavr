import struct
import sys
import math
from collections import defaultdict

path = sys.argv[1] if len(sys.argv) > 1 else r"C:\Program Files (x86)\Steam\steamapps\common\Ghost of Tsushima DIRECTOR'S CUT\tsushimavr_cbv.bin"
with open(path, "rb") as f:
    blob = f.read()

magic, version, record_size, sample_bytes, reserved = struct.unpack_from("<8sIIII", blob, 0)
print("magic", magic, "record", record_size, "sample", sample_bytes, "len", len(blob))
count = (len(blob) - 24) // record_size
print("records", count)

series = defaultdict(list)
for i in range(count):
    off = 24 + i * record_size
    frame, va, tick, h, size = struct.unpack_from("<QQQII", blob, off)
    data = blob[off + 32: off + 32 + sample_bytes]
    if size < 64:
        continue
    for moff in range(0, min(size, sample_bytes) - 63, 16):
        vals = struct.unpack_from("<16f", data, moff)
        r = vals[0:3]
        u = vals[4:7]
        fwd = vals[8:11]
        def norm(v):
            return math.sqrt(sum(x * x for x in v))
        nr, nu, nf = norm(r), norm(u), norm(fwd)
        if abs(nr - 1) > 0.02 or abs(nu - 1) > 0.02 or abs(nf - 1) > 0.02:
            continue
        # reject near-identity static matrices later by change
        series[(va, moff)].append((tick, r, u, fwd, vals[12:15]))

changed = []
for key, entries in series.items():
    if len(entries) < 4:
        continue
    first = entries[0]
    last = entries[-1]
    dr = sum((a - b) ** 2 for a, b in zip(first[1], last[1])) ** 0.5
    du = sum((a - b) ** 2 for a, b in zip(first[2], last[2])) ** 0.5
    df = sum((a - b) ** 2 for a, b in zip(first[3], last[3])) ** 0.5
    total = dr + du + df
    if total > 0.15:
        changed.append((total, key, first, last, len(entries)))

changed.sort(reverse=True, key=lambda x: x[0])
print("changing matrices", len(changed))
for total, key, first, last, n in changed[:25]:
    print(f"delta={total:.3f} va={key[0]:#x} off={key[1]:#x} n={n} "
          f"t0={first[4]} t1={last[4]} r0={first[1]} r1={last[1]}")
