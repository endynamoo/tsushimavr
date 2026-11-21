#!/usr/bin/env python3
"""External matrix scan (no in-game deadline): find 4x4 affine matrices.

Usage:
  python tools/matrix_scan.py out_scan.txt

Writes the same address|module|m0..m15 format as the in-game scanner so the
existing diff tools work.
"""

from __future__ import annotations

import ctypes
import ctypes.wintypes as wt
import math
import struct
import sys

import numpy as np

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


def is_basis(m: list[float]) -> bool:
    def norm(a: list[float]) -> float:
        return math.sqrt(sum(v * v for v in a))

    def dot(a: list[float], b: list[float]) -> float:
        return sum(x * y for x, y in zip(a, b))

    rows = [m[0:3], m[4:7], m[8:11]]
    for row in rows:
        if abs(norm(row) - 1.0) > 0.08:
            return False
    for i in range(3):
        for j in range(i + 1, 3):
            if abs(dot(rows[i], rows[j])) > 0.08:
                return False
    return True


def main() -> int:
    out_path = sys.argv[1] if len(sys.argv) > 1 else "scan_python.txt"
    pid = find_pid()
    handle = ctypes.windll.kernel32.OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ,
                                               False, pid)
    if not handle:
        raise SystemExit(f"OpenProcess failed: {ctypes.GetLastError()}")

    chunk = 8 * 1024 * 1024
    count = 0
    scanned = 0
    with open(out_path, "w", encoding="utf-8") as out:
        for base, size in regions(handle):
            if size > 512 * 1024 * 1024:
                continue
            offset = 0
            while offset < size:
                length = min(chunk, size - offset)
                data = read(handle, base + offset, length)
                if data and len(data) >= 64:
                    scanned += len(data)
                    arr = np.frombuffer(data, dtype="<u4")
                    # m15 == 1.0f at a 16-byte-aligned float index.
                    ones = np.nonzero(arr[15::4] == 0x3F800000)[0]
                    for index in ones:
                        start = int(index) * 16  # byte offset of matrix start
                        if start + 64 > len(data):
                            continue
                        values = list(struct.unpack_from("<16f", data, start))
                        if not is_basis(values):
                            continue
                        row_affine = (abs(values[12]) < 1e-5 and abs(values[13]) < 1e-5
                                      and abs(values[14]) < 1e-5 and abs(values[15] - 1) < 1e-4)
                        col_affine = (abs(values[3]) < 1e-5 and abs(values[7]) < 1e-5
                                      and abs(values[11]) < 1e-5 and abs(values[15] - 1) < 1e-4)
                        if not row_affine and not col_affine:
                            continue
                        address = base + offset + start
                        out.write(f"0x{address:X}|?|")
                        out.write("|".join(f"{v:.7g}" for v in values))
                        out.write("\n")
                        count += 1
                offset += length
    ctypes.windll.kernel32.CloseHandle(handle)
    print(f"pid={pid} scanned={scanned / (1024 * 1024):.0f}MB matrices={count} -> {out_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
