#!/usr/bin/env python3
"""Temporarily poke a candidate matrix and restore it.

Usage:
  python tools/poke_matrix.py 0xADDRESS --mode translate --amount 100 --seconds 2

Writes the modified 4x4 every few milliseconds so the game cannot overwrite it
mid-test, then restores the original bytes.
"""

from __future__ import annotations

import argparse
import ctypes
import ctypes.wintypes as wt
import struct
import time

PROCESS_VM_READ = 0x0010
PROCESS_VM_WRITE = 0x0020
PROCESS_VM_OPERATION = 0x0008
PROCESS_QUERY_INFORMATION = 0x0400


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


def find_pid(name: str = "GhostOfTsushima.exe") -> int:
    k32 = ctypes.windll.kernel32
    snap = k32.CreateToolhelp32Snapshot(2, 0)
    entry = PROCESSENTRY32()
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


def read(handle, address: int, size: int) -> bytes:
    buffer = ctypes.create_string_buffer(size)
    read_size = ctypes.c_size_t(0)
    if not ctypes.windll.kernel32.ReadProcessMemory(
            handle, ctypes.c_void_p(address), buffer, size, ctypes.byref(read_size)):
        raise SystemExit(f"ReadProcessMemory failed at 0x{address:X}: {ctypes.GetLastError()}")
    return buffer.raw[: read_size.value]


def write(handle, address: int, data: bytes) -> None:
    written = ctypes.c_size_t(0)
    if not ctypes.windll.kernel32.WriteProcessMemory(
            handle, ctypes.c_void_p(address), data, len(data), ctypes.byref(written)):
        raise SystemExit(f"WriteProcessMemory failed at 0x{address:X}: {ctypes.GetLastError()}")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("address")
    parser.add_argument("--pid", type=int, default=0)
    parser.add_argument("--mode", choices=["translate", "yaw", "freeze"], default="translate")
    parser.add_argument("--amount", type=float, default=100.0)
    parser.add_argument("--seconds", type=float, default=2.0)
    args = parser.parse_args()

    pid = args.pid or find_pid()
    address = int(args.address, 0)
    k32 = ctypes.windll.kernel32
    handle = k32.OpenProcess(
        PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION | PROCESS_QUERY_INFORMATION,
        False, pid)
    if not handle:
        raise SystemExit(f"OpenProcess failed: {ctypes.GetLastError()}")

    original = read(handle, address, 64)
    values = list(struct.unpack("<16f", original))
    modified = list(values)

    if args.mode == "translate":
        # Both common affine layouts: row-major translation m12..m14, column-major m3,m7,m11.
        modified[12] += args.amount
    elif args.mode == "yaw":
        import math
        angle = math.radians(args.amount)
        c, s = math.cos(angle), math.sin(angle)
        # Rotate the 3x3 basis around the Z axis (view-space yaw).
        for i in range(3):
            x, y = values[i * 4], values[i * 4 + 1]
            modified[i * 4] = c * x - s * y
            modified[i * 4 + 1] = s * x + c * y
    else:
        modified = values

    packed = struct.pack("<16f", *modified)
    print(f"pid={pid} address=0x{address:X} mode={args.mode} amount={args.amount} "
          f"seconds={args.seconds}")
    print("original translation:", values[12:15])

    end = time.time() + args.seconds
    try:
        while time.time() < end:
            write(handle, address, packed)
            time.sleep(0.003)
    finally:
        write(handle, address, original)
        k32.CloseHandle(handle)
        print("restored")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
