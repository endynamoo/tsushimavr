import pefile
import sys

path = r"C:\Apps\ghidra_projects\Got.exe"
pe = pefile.PE(path)
targets = [0xEDEEF0, 0xEDF068, 0xAB3C3E, 0xB2E1BC, 0xB2E1B7, 0x576FCA, 0xEED5D6, 0xEEDB8F]
entries = []
for entry in pe.DIRECTORY_ENTRY_EXCEPTION:
    begin = entry.struct.BeginAddress
    end = entry.struct.EndAddress
    entries.append((begin, end))
entries.sort()
print("runtime functions", len(entries))
for target in targets:
    match = None
    for begin, end in entries:
        if begin <= target < end:
            match = (begin, end)
            break
    if match:
        print(f"{target:#x} in function {match[0]:#x}..{match[1]:#x} (size {match[1]-match[0]:#x})")
    else:
        print(f"{target:#x} not in runtime table")

