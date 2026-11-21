import ctypes, struct, sys, time
from ctypes import wintypes

pid = int(sys.argv[1])
address = int(sys.argv[2], 0)
values = [float(v) for v in sys.argv[3:6]]
PROCESS_VM_WRITE = 0x20
PROCESS_VM_OPERATION = 0x08
PROCESS_QUERY_INFORMATION = 0x400
k32 = ctypes.WinDLL('kernel32', use_last_error=True)
h = k32.OpenProcess(PROCESS_VM_WRITE | PROCESS_VM_OPERATION | PROCESS_QUERY_INFORMATION, False, pid)
if not h:
    print('open failed', ctypes.get_last_error()); sys.exit(1)
data = struct.pack('<3f', *values)
written = ctypes.c_size_t(0)
ok = k32.WriteProcessMemory(h, ctypes.c_void_p(address + 48), data, len(data), ctypes.byref(written))
print('write', ok, written.value, 'err', ctypes.get_last_error())
k32.CloseHandle(h)
