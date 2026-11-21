#!/usr/bin/env python3
"""Hold a yaw offset on a live camera matrix (per-frame read-modify-write).

Usage:
  python tools/hold_matrix.py 0xADDRESS --yaw 10 --seconds 2

Each iteration reads the current 64 bytes, rotates the 3x3 basis around Z by
`yaw` degrees, and writes it back, so the offset follows the game's own camera
motion instead of freezing it. Restores the last unmodified read on exit.
"""

from __future__ import annotations

import argparse
import ctypes
import ctypes.wintypes as wt
import math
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


def read(handle, address: int) -> bytes:
    buffer = ctypes.create_string_buffer(64)
    got = ctypes.c_size_t(0)
    if not ctypes.windll.kernel32.ReadProcessMemory(
            handle, ctypes.c_void_p(address), buffer, 64, ctypes.byref(got)):
        raise SystemExit(f"ReadProcessMemory failed: {ctypes.GetLastError()}")
    return buffer.raw[:64]


def write(handle, address: int, data: bytes) -> None:
    wrote = ctypes.c_size_t(0)
    if not ctypes.windll.kernel32.WriteProcessMemory(
            handle, ctypes.c_void_p(address), data, len(data), ctypes.byref(wrote)):
        raise SystemExit(f"WriteProcessMemory failed: {ctypes.GetLastError()}")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("address")
    parser.add_argument("--yaw", type=float, default=10.0)
    parser.add_argument("--seconds", type=float, default=2.0)
    parser.add_argument("--pid", type=int, default=0)
    args = parser.parse_args()

    pid = args.pid or find_pid()
    address = int(args.address, 0)
    k32 = ctypes.windll.kernel32
    handle = k32.OpenProcess(
        PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION | PROCESS_QUERY_INFORMATION,
        False, pid)
    if not handle:
        raise SystemExit(f"OpenProcess failed: {ctypes.GetLastError()}")

    angle = math.radians(args.yaw)
    c, s = math.cos(angle), math.sin(angle)
    last_original = b""
    frames = 0
    end = time.time() + args.seconds
    try:
        while time.time() < end:
            original = read(handle, address)
            last_original = original
            values = list(struct.unpack("<16f", original))
            # Rotate the 3x3 basis around Z (yaw).
            for i in range(3):
                x, y = values[i * 4], values[i * 4 + 1]
                values[i * 4] = c * x - s * y
                values[i * 4 + 1] = s * x + c * y
            write(handle, address, struct.pack("<16f", *values))
            frames += 1
            time.sleep(0.004)
    finally:
        if last_original:
            write(handle, address, last_original)
        k32.CloseHandle(handle)
        print(f"pid={pid} address=0x{address:X} yaw={args.yaw} frames={frames} restored")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
