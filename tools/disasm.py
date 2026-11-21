#!/usr/bin/env python3
"""Disassemble live process memory (x64) with Capstone.

Usage:
  python tools/disasm.py 0x7FF7103AF000 --size 256
"""

from __future__ import annotations

import argparse
import ctypes
import ctypes.wintypes as wt
import sys

import capstone

PROCESS_QUERY_INFORMATION = 0x0400
PROCESS_VM_READ = 0x0010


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


def read(pid: int, address: int, size: int) -> bytes:
    handle = ctypes.windll.kernel32.OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ,
                                               False, pid)
    if not handle:
        raise SystemExit(f"OpenProcess failed: {ctypes.GetLastError()}")
    buffer = ctypes.create_string_buffer(size)
    got = ctypes.c_size_t(0)
    ok = ctypes.windll.kernel32.ReadProcessMemory(
        handle, ctypes.c_void_p(address), buffer, size, ctypes.byref(got))
    ctypes.windll.kernel32.CloseHandle(handle)
    if not ok:
        raise SystemExit(f"ReadProcessMemory failed: {ctypes.GetLastError()}")
    return buffer.raw[: got.value]


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("address")
    parser.add_argument("--size", type=lambda s: int(s, 0), default=256)
    parser.add_argument("--pid", type=int, default=0)
    parser.add_argument("--mark", type=lambda s: int(s, 0), default=0,
                        help="address to annotate with >>>")
    args = parser.parse_args()

    pid = args.pid or find_pid()
    address = int(args.address, 0)
    data = read(pid, address, args.size)
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
    md.detail = True
    for insn in md.disasm(data, address):
        mark = ">>>" if args.mark and insn.address <= args.mark < insn.address + insn.size else "   "
        text = f"{mark} 0x{insn.address:X}: {insn.mnemonic:<8} {insn.op_str}"
        if args.mark and insn.address <= args.mark < insn.address + insn.size:
            text += f"   ; writes 0x{args.mark:X}"
        print(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
