import pefile
import capstone
import sys

path = r"C:\Apps\ghidra_projects\Got.exe"
start = int(sys.argv[1], 0)
size = int(sys.argv[2], 0) if len(sys.argv) > 2 else 0x200
pe = pefile.PE(path, fast_load=True)
for section in pe.sections:
    if section.VirtualAddress <= start < section.VirtualAddress + section.Misc_VirtualSize:
        file_offset = section.PointerToRawData + (start - section.VirtualAddress)
        data = pe.__data__[file_offset:file_offset + size]
        md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        md.detail = True
        for ins in md.disasm(data, start):
            line = f"{ins.address:X}: {ins.mnemonic} {ins.op_str}"
            print(line)
        break
