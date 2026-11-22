import ctypes
import math
import struct
import sys
import time

pid = int(sys.argv[1])
palette = int(sys.argv[2], 0)
count = int(sys.argv[3]) if len(sys.argv) > 3 else 655
seconds = float(sys.argv[4]) if len(sys.argv) > 4 else 15.0
indices = [417, 505, 553, 293, 356, 490, 70, 22]
pairs = [(417, 505), (505, 553), (293, 553), (293, 505), (417, 553), (505, 490), (553, 490), (505, 356)]
k = ctypes.WinDLL('kernel32', use_last_error=True)
h = k.OpenProcess(0x0410, False, pid)
data = (ctypes.c_char * (count * 64))()
read = ctypes.c_size_t()
baseline = None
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
    distances = {pair: math.dist(points[pair[0]], points[pair[1]]) for pair in pairs}
    if baseline is None:
        baseline = distances
        print('baseline', {f'{a}-{b}': round(v, 2) for (a, b), v in distances.items()}, flush=True)
    moved = {f'{a}-{b}': round(v - baseline[(a, b)], 2) for (a, b), v in distances.items() if abs(v - baseline[(a, b)]) > 0.5}
    if moved:
        print('delta', moved, flush=True)
    time.sleep(0.1)
