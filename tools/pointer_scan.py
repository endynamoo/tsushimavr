#!/usr/bin/env python3
"""Pointer scan: find pointers to an address in a running process.

Usage:
  python tools/pointer_scan.py 0x203C90E81A0 [--depth 2] [--max-hits 200]

Reads writable committed memory in chunks and searches for the little-endian
8-byte target. Prints the containing module (or "?") for each hit.
"""

from __future__ import annotations

import argparse
import ctypes
import ctypes.wintypes as wt
import struct
import sys

try:
    import numpy as np
except ImportError:
    np = None

PROCESS_QUERY_INFORMATION = 0x0400
PROCESS_VM_READ = 0x0010
MEM_COMMIT = 0x1000


class MEMORY_BASIC_INFORMATION64(ctypes.Structure):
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


class MODULEENTRY32(ctypes.Structure):
    _fields_ = [
        ("dwSize", wt.DWORD),
        ("th32ModuleID", wt.DWORD),
        ("th32ProcessID", wt.DWORD),
        ("GlblcntUsage", wt.DWORD),
        ("ProccntUsage", wt.DWORD),
        ("modBaseAddr", ctypes.POINTER(ctypes.c_byte)),
        ("modBaseSize", wt.DWORD),
        ("hModule", wt.HMODULE),
        ("szModule", ctypes.c_char * 256),
        ("szExePath", ctypes.c_char * 260),
    ]


def find_pid(name: str = "GhostOfTsushima.exe") -> int:
    k32 = ctypes.windll.kernel32
    snap = k32.CreateToolhelp32Snapshot(2, 0)
    entry = MODULEENTRY32()
    entry.dwSize = ctypes.sizeof(entry)
    # PROCESSENTRY32 has a different layout; use the module list as a fallback.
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
    try:
        if k32.Process32First(snap, ctypes.byref(pe)):
            while True:
                if pe.szExeFile.decode(errors="ignore").lower() == name.lower():
                    return pe.th32ProcessID
                if not k32.Process32Next(snap, ctypes.byref(pe)):
                    break
    finally:
        k32.CloseHandle(snap)
    raise SystemExit(f"{name} not running")


def modules(pid: int):
    k32 = ctypes.windll.kernel32
    snap = k32.CreateToolhelp32Snapshot(8, pid)  # TH32CS_SNAPMODULE
    result = []
    entry = MODULEENTRY32()
    entry.dwSize = ctypes.sizeof(entry)
    try:
        if k32.Module32First(snap, ctypes.byref(entry)):
            while True:
                base = ctypes.cast(entry.modBaseAddr, ctypes.c_void_p).value or 0
                result.append((base, base + entry.modBaseSize,
                               entry.szModule.decode(errors="ignore")))
                if not k32.Module32Next(snap, ctypes.byref(entry)):
                    break
    finally:
        k32.CloseHandle(snap)
    return result


def module_of(mods, address: int) -> str:
    for base, end, name in mods:
        if base <= address < end:
            return name
    return "?"


def read(handle, address: int, size: int):
    buffer = ctypes.create_string_buffer(size)
    read_size = ctypes.c_size_t(0)
    if not ctypes.windll.kernel32.ReadProcessMemory(
            handle, ctypes.c_void_p(address), buffer, size, ctypes.byref(read_size)):
        return None
    return buffer.raw[: read_size.value]


def regions(handle):
    address = 0
    mbi = MEMORY_BASIC_INFORMATION64()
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
        if size == 0:
            address += 0x1000
        else:
            address = base + size


def scan(handle, mods, target: int, max_hits: int = 200):
    needle = struct.pack("<Q", target)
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
                    if index % 8 == 0:
                        address = base + offset + index
                        hits.append((address, module_of(mods, address)))
                        if len(hits) >= max_hits:
                            return hits
                    start = index + 1
            offset += length
    return hits


def allocation_range(handle, address: int) -> tuple[int, int]:
    mbi = MEMORY_BASIC_INFORMATION64()
    if ctypes.windll.kernel32.VirtualQueryEx(
            handle, ctypes.c_void_p(address), ctypes.byref(mbi), ctypes.sizeof(mbi)) == 0:
        return address, address + 0x1000
    base = mbi.AllocationBase
    # Walk the allocation's regions (heap blocks can span several).
    end = base
    cursor = base
    for _ in range(64):
        if ctypes.windll.kernel32.VirtualQueryEx(
                handle, ctypes.c_void_p(cursor), ctypes.byref(mbi), ctypes.sizeof(mbi)) == 0:
            break
        if mbi.AllocationBase != base:
            break
        end = mbi.BaseAddress + mbi.RegionSize
        cursor = end
    return base, end


def scan_range(handle, mods, lo: int, hi: int, max_hits: int = 200):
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
                if np is not None:
                    values = np.frombuffer(data, dtype="<u8")
                    mask = (values >= lo) & (values < hi)
                    for index in np.nonzero(mask)[0]:
                        hits.append((base + offset + int(index) * 8,
                                     module_of(mods, base + offset + int(index) * 8)))
                        if len(hits) >= max_hits:
                            return hits
                else:
                    for index in range(0, len(data) - 7, 8):
                        value = struct.unpack_from("<Q", data, index)[0]
                        if lo <= value < hi:
                            hits.append((base + offset + index,
                                         module_of(mods, base + offset + index)))
                            if len(hits) >= max_hits:
                                return hits
            offset += length
    return hits


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("target")
    parser.add_argument("--pid", type=int, default=0)
    parser.add_argument("--depth", type=int, default=1)
    parser.add_argument("--max-hits", type=int, default=200)
    parser.add_argument("--range", action="store_true",
                        help="search for pointers into the target's containing allocation")
    args = parser.parse_args()

    pid = args.pid or find_pid()
    k32 = ctypes.windll.kernel32
    handle = k32.OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, False, pid)
    if not handle:
        raise SystemExit(f"OpenProcess failed: {ctypes.GetLastError()}")
    mods = modules(pid)

    level = [int(args.target, 0)]
    for depth in range(args.depth):
        all_hits = []
        for target in level:
            if args.range:
                lo, hi = allocation_range(handle, target)
                hits = scan_range(handle, mods, lo, hi, args.max_hits)
                print(f"level {depth + 1}: {len(hits)} pointers into 0x{lo:X}..0x{hi:X} "
                      f"(target 0x{target:X})")
            else:
                hits = scan(handle, mods, target, args.max_hits)
                print(f"level {depth + 1}: {len(hits)} pointers to 0x{target:X}")
            for address, module in hits[:60]:
                print(f"  0x{address:X} {module}")
            all_hits.extend(address for address, _module in hits)
        level = all_hits[:50]
        if not level:
            break
    k32.CloseHandle(handle)
    return 0


if __name__ == "__main__":
    sys.exit(main())
