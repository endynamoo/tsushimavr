import pefile
import capstone
import sys

path = r"C:\Apps\ghidra_projects\Got.exe"
start = int(sys.argv[1], 0)
size = int(sys.argv[2], 0)
pe = pefile.PE(path, fast_load=True)
for section in pe.sections:
    if section.VirtualAddress <= start < section.VirtualAddress + section.Misc_VirtualSize:
        file_offset = section.PointerToRawData + (start - section.VirtualAddress)
        data = pe.__data__[file_offset:file_offset + size]
        md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        offset = 0
        while offset < len(data):
            got = False
            for ins in md.disasm(data[offset:offset + 15], start + offset):
                print(f"{ins.address:X}: {ins.mnemonic} {ins.op_str}")
                offset += ins.size
                got = True
                break
            if not got:
                print(f"{start+offset:X}: db {data[offset]:02x}")
                offset += 1
        break
