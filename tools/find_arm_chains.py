import ctypes, struct, math, sys
from ctypes import wintypes

pid = int(sys.argv[1])
palette = int(sys.argv[2], 0)
count = int(sys.argv[3]) if len(sys.argv) > 3 else 655
PROCESS_QUERY_INFORMATION = 0x0400
PROCESS_VM_READ = 0x0010
k32 = ctypes.WinDLL('kernel32', use_last_error=True)
h = k32.OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, False, pid)
if not h:
    print('open failed', ctypes.get_last_error()); sys.exit(1)
data = (ctypes.c_char * (count * 0x40))()
read = ctypes.c_size_t(0)
ok = k32.ReadProcessMemory(h, ctypes.c_void_p(palette), data, len(data), ctypes.byref(read))
print('read', ok, read.value)
if not ok:
    sys.exit(1)
positions = []
for i in range(count):
    m = struct.unpack_from('<16f', data, i * 0x40)
    positions.append((m[12], m[13], m[14]))
def d(a,b):
    return math.dist(a,b)
# pair distances in the arm range; report best triples
best = []
for a in range(count):
    for b in range(count):
        if a == b: continue
        ab = d(positions[a],positions[b])
        if not (20.0 < ab < 38.0): continue
        for c in range(count):
            if c in (a,b): continue
            bc = d(positions[b],positions[c])
            if not (15.0 < bc < 32.0): continue
            ac = d(positions[a],positions[c])
            if ac > 70.0: continue
            score = abs(ab-29.18)+abs(bc-24.08)
            if len(best) < 40 or score < best[-1][0]:
                best.append((score,a,b,c,ab,bc,ac,positions[a],positions[c]))
                best.sort(key=lambda x:x[0])
                best = best[:40]
for row in best[:25]:
    score,a,b,c,ab,bc,ac,pa,pc = row
    print(f"chain {a}->{b}->{c} len={ab:.2f}/{bc:.2f}/{ac:.2f} score={score:.2f} a={pa} c={pc}")
