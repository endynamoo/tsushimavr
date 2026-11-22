import ctypes
import math
import struct
import sys
import time

pid = int(sys.argv[1])
palette = int(sys.argv[2], 0)
count = int(sys.argv[3]) if len(sys.argv) > 3 else 655
seconds = float(sys.argv[4]) if len(sys.argv) > 4 else 15.0
indices = [417, 505, 356, 293, 553, 490, 70, 22, 123, 18]
k = ctypes.WinDLL('kernel32', use_last_error=True)
h = k.OpenProcess(0x0410, False, pid)
data = (ctypes.c_char * (count * 64))()
read = ctypes.c_size_t()
baseline = None
baseline_rel = None
end = time.time() + seconds
while time.time() < end:
    if not k.ReadProcessMemory(h, ctypes.c_void_p(palette), data, len(data), ctypes.byref(read)):
        print('read failed', ctypes.get_last_error(), flush=True)
        time.sleep(0.2)
        continue
    points = {}
    for index in indices:
        m = struct.unpack_from('<16f', data, index * 64)
        points[index] = (m[12], m[13], m[14])
    if baseline is None:
        baseline = points
        print('baseline', {i: tuple(round(v, 1) for v in points[i]) for i in indices}, flush=True)
    root = points[70]
    rel = {i: (points[i][0]-root[0], points[i][1]-root[1], points[i][2]-root[2]) for i in indices}
    if baseline_rel is None:
        baseline_rel = rel
    deltas = {i: math.dist(rel[i], baseline_rel[i]) for i in indices}
    moving = {i: round(d, 1) for i, d in deltas.items() if d > 0.5}
    if moving:
        print('rel', moving, flush=True)
    time.sleep(0.1)

