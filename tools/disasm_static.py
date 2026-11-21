import pefile, capstone
import sys

path = r"C:\Program Files (x86)\Steam\steamapps\common\Ghost of Tsushima DIRECTOR'S CUT\GhostOfTsushima.exe"
pe = pefile.PE(path, fast_load=True)
rva = int(sys.argv[1], 0) if len(sys.argv) > 1 else 0xEDF068
for section in pe.sections:
    if section.VirtualAddress <= rva < section.VirtualAddress + section.Misc_VirtualSize:
        file_offset = section.PointerToRawData + (rva - section.VirtualAddress)
        print("section", section.Name, "raw", hex(file_offset))
        start = file_offset - 0x100
        data = pe.__data__[start:file_offset + 0x100]
        md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        for ins in md.disasm(data, rva - 0x100):
            marker = " <===" if ins.address == rva else ""
            print(f"{ins.address:X}: {ins.mnemonic} {ins.op_str}{marker}")
        break
