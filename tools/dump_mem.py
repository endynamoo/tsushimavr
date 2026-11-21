#!/usr/bin/env python3
"""Read process memory around a candidate address (camera hunt helper).

Usage:
  python tools/dump_mem.py 0x203C90E7E00 0x1000
  python tools/dump_mem.py 0x203C90E7E00 0x1000 --proj

Prints floats in 16-float blocks and, with --proj, flags projection-like
matrices (last element ~0, near-plane term ~1 or -1).
"""

from __future__ import annotations

import argparse
import ctypes
import ctypes.wintypes as wt
import math
import struct
import sys

PROCESS_VM_READ = 0x0010
PROCESS_QUERY_INFORMATION = 0x0400


def find_pid(name: str = "GhostOfTsushima.exe") -> int:
    k32 = ctypes.windll.kernel32
    snap = k32.CreateToolhelp32Snapshot(2, 0)
    entry = ctypes.create_string_buffer(1024)
    # Use a simple WMI-free fallback: enumerate via tasklist through powershell is
    # overkill; use the Toolhelp structure.
    class PROCESSENTRY32(ctypes.Structure):
        _fields_ = [
            ("dwSize", wt.DWORD),
            ("cntUsage", wt.DWORD),
            ("th32ProcessID", wt.DWORD),
            ("th32DefaultHeapID", ctypes.POINTER(ctypes.c_ulong)),
            ("th32ModuleID", wt.DWORD),
            ("cntThreads", wt.DWORD),
            ("th32ParentProcessID", wt.DWORD),
            ("pcPriClassBase", ctypes.c_long),
            ("dwFlags", wt.DWORD),
            ("szExeFile", ctypes.c_char * 260),
        ]

    pe = PROCESSENTRY32()
    pe.dwSize = ctypes.sizeof(pe)
    if k32.Process32First(snap, ctypes.byref(pe)):
        while True:
            if pe.szExeFile.decode(errors="ignore").lower() == name.lower():
                pid = pe.th32ProcessID
                k32.CloseHandle(snap)
                return pid
            if not k32.Process32Next(snap, ctypes.byref(pe)):
                break
    k32.CloseHandle(snap)
    raise SystemExit(f"process {name} not found")


def read(pid: int, address: int, size: int) -> bytes:
    k32 = ctypes.windll.kernel32
    handle = k32.OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, False, pid)
    if not handle:
        raise SystemExit(f"OpenProcess failed: {ctypes.GetLastError()}")
    buffer = ctypes.create_string_buffer(size)
    read_size = ctypes.c_size_t(0)
    ok = k32.ReadProcessMemory(handle, ctypes.c_void_p(address), buffer, size,
                               ctypes.byref(read_size))
    k32.CloseHandle(handle)
    if not ok:
        raise SystemExit(f"ReadProcessMemory failed at 0x{address:X}: {ctypes.GetLastError()}")
    return buffer.raw[: read_size.value]


def is_projection(values: list[float]) -> bool:
    if not all(math.isfinite(v) and abs(v) < 1e9 for v in values):
        return False
    # D3D reversed-Z projection: m[15] ~ 0, m[11] ~ 1 or -1 (row-major)
    if abs(values[15]) < 0.01 and abs(values[11]) > 0.9:
        return True
    # column-major: m[15] ~ 0, m[14] ~ -1, m[12] ~ near
    if abs(values[15]) < 0.01 and abs(values[14]) > 0.9:
        return True
    return False


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("address")
    parser.add_argument("size", type=lambda s: int(s, 0))
    parser.add_argument("--pid", type=int, default=0)
    parser.add_argument("--proj", action="store_true")
    parser.add_argument("--step", type=int, default=64,
                        help="bytes per printed row (16 = one float4 per line)")
    args = parser.parse_args()

    pid = args.pid or find_pid()
    address = int(args.address, 0)
    data = read(pid, address, args.size)
    print(f"pid={pid} address=0x{address:X} read={len(data)}")

    base = address
    step = max(16, args.step)
    for block in range(0, len(data) - 15, step):
        values = struct.unpack_from("<4f", data, block)
        if step == 16:
            print(f"0x{base + block:X}  " + " ".join(f"{v: .6f}" for v in values))
            continue
        if args.proj:
            wide = struct.unpack_from("<16f", data, block)
            if not is_projection(list(wide)):
                continue
        print(f"\n0x{base + block:X}")
        for row in range(0, min(step, len(data) - block), 16):
            row_values = struct.unpack_from("<4f", data, block + row)
            print("  " + " ".join(f"{v: .5f}" for v in row_values))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
