import ctypes, struct, sys

pid = int(sys.argv[1])
rig = int(sys.argv[2], 0)
size = int(sys.argv[3], 0) if len(sys.argv) > 3 else 0x2000
k = ctypes.WinDLL('kernel32', use_last_error=True)
h = k.OpenProcess(0x0410, False, pid)
data = (ctypes.c_char * size)()
read = ctypes.c_size_t(0)
if not k.ReadProcessMemory(h, ctypes.c_void_p(rig), data, size, ctypes.byref(read)):
    print('read failed', ctypes.get_last_error()); sys.exit(1)
raw = bytes(data[:read.value])
print('read', len(raw))
count = 655
for width in (2, 4):
    for off in range(0, len(raw) - count * width, 4 if width == 2 else 4):
        vals = struct.unpack_from('<' + ('h' if width == 2 else 'i') * count, raw, off)
        if all(-1 <= v < count for v in vals) and sum(1 for i, v in enumerate(vals) if 0 <= v < i) > count * 0.9:
            parents = sum(1 for i, v in enumerate(vals) if 0 <= v < i)
            roots = sum(1 for v in vals if v < 0)
            print(f"candidate offset={off:#x} width={width} parents<child={parents} roots={roots} first={vals[:12]}")
