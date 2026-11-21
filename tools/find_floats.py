#!/usr/bin/env python3
"""Find a float3 (world position) in the game process and dump matrix context."""

from __future__ import annotations

import argparse
import ctypes
import ctypes.wintypes as wt
import math
import struct
import sys

PROCESS_QUERY_INFORMATION = 0x0400
PROCESS_VM_READ = 0x0010
MEM_COMMIT = 0x1000


class MBI(ctypes.Structure):
    _fields_ = [
        ("BaseAddress", ctypes.c_ulonglong),
        ("AllocationBase", ctypes.c_ulonglong),
        ("AllocationProtect", wt.DWORD),
        ("__alignment1", wt.DWORD),
        ("RegionSize", ctypes.c_ulonglong),
        ("State", wt.DWORD),
        ("Protect", wt.DWORD),
        ("Type", wt.DWORD),
        ("__alignment2", wt.DWORD),
    ]


class PE32(ctypes.Structure):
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


def find_pid(name: str = "GhostOfTsushima.exe") -> int:
    k32 = ctypes.windll.kernel32
    snap = k32.CreateToolhelp32Snapshot(2, 0)
    entry = PE32()
    entry.dwSize = ctypes.sizeof(entry)
    try:
        if k32.Process32First(snap, ctypes.byref(entry)):
            while True:
                if entry.szExeFile.decode(errors="ignore").lower() == name.lower():
                    return entry.th32ProcessID
                if not k32.Process32Next(snap, ctypes.byref(entry)):
                    break
    finally:
        k32.CloseHandle(snap)
    raise SystemExit(f"{name} not running")


def read(handle, address: int, size: int):
    buffer = ctypes.create_string_buffer(size)
    got = ctypes.c_size_t(0)
    if not ctypes.windll.kernel32.ReadProcessMemory(
            handle, ctypes.c_void_p(address), buffer, size, ctypes.byref(got)):
        return None
    return buffer.raw[: got.value]


def regions(handle):
    address = 0
    mbi = MBI()
    while address < 0x7FFFFFFFFFFF:
        if ctypes.windll.kernel32.VirtualQueryEx(
                handle, ctypes.c_void_p(address), ctypes.byref(mbi),
                ctypes.sizeof(mbi)) == 0:
            address += 0x1000
            continue
        base = mbi.BaseAddress
        size = mbi.RegionSize
        if mbi.State == MEM_COMMIT and not (mbi.Protect & 0x100) and not (mbi.Protect & 0x01):
            yield base, size
        address = base + size if size else address + 0x1000


def is_matrix(m: list[float]) -> bool:
    if not all(math.isfinite(v) and abs(v) < 1e8 for v in m):
        return False
    # row-major affine: last row 0,0,0,1
    if abs(m[12]) < 0.01 and abs(m[13]) < 0.01 and abs(m[14]) < 0.01 and abs(m[15] - 1) < 0.01:
        return True
    # column-major affine: last column 0,0,0,1
    if abs(m[3]) < 0.01 and abs(m[7]) < 0.01 and abs(m[11]) < 0.01 and abs(m[15] - 1) < 0.01:
        return True
    return False


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("point", help="x,y,z")
    parser.add_argument("--tolerance", type=float, default=0.0)
    parser.add_argument("--pid", type=int, default=0)
    args = parser.parse_args()

    x, y, z = (float(v) for v in args.point.split(","))
    needle = struct.pack("<3f", x, y, z)
    pid = args.pid or find_pid()
    handle = ctypes.windll.kernel32.OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ,
                                               False, pid)
    if not handle:
        raise SystemExit(f"OpenProcess failed: {ctypes.GetLastError()}")

    hits = []
    chunk = 4 * 1024 * 1024
    for base, size in regions(handle):
        if size > 512 * 1024 * 1024:
            continue
        offset = 0
        while offset < size:
            length = min(chunk, size - offset)
            data = read(handle, base + offset, length)
            if data:
                start = 0
                while True:
                    index = data.find(needle, start)
                    if index < 0:
                        break
                    hits.append(base + offset + index)
                    if len(hits) > 200:
                        break
                    start = index + 1
            offset += length
        if len(hits) > 200:
            break

    print(f"pid={pid} point=({x},{y},{z}) hits={len(hits)}")
    for address in hits[:20]:
        print(f"\n0x{address:X}")
        context = read(handle, address - 0x40, 0x100)
        if not context:
            continue
        for block in range(0, len(context) - 63, 16):
            values = struct.unpack_from("<16f", context, block)
            if is_matrix(list(values)):
                print(f"  matrix at 0x{address - 0x40 + block:X}")
                for row in range(4):
                    print("    " + " ".join(f"{v: .4f}" for v in values[row * 4:(row + 1) * 4]))
    ctypes.windll.kernel32.CloseHandle(handle)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
