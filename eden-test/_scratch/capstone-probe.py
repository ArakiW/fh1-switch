import struct
from capstone import *

P = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
d = open(P, "rb").read()

CAND = [
    ("raw BE, base 0x823E0000", False, 0x823E0000),
    ("byte-swapped, base 0x823E0000", True, 0x823E0000),
]

for label, swap, base in CAND:
    md = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN)
    md.detail = False
    print("=== %s ===" % label)
    for start in (0x3D6800, 0x400000, 0x800000, 0x1000000):
        chunk = d[start:start+256]
        if swap:
            chunk = b"".join(chunk[i:i+4][::-1] for i in range(0, len(chunk), 4))
        try:
            ins = list(md.disasm(chunk, base))
        except Exception as e:
            print("   0x%07X: error %s" % (start, e)); continue
        if len(ins) < 8:
            print("   0x%07X: only %d instructions decoded" % (start, len(ins)))
            continue
        print("   0x%07X -> %d insns, first 6:" % (start, len(ins)))
        for i in ins[:6]:
            print("      %08X  %-10s %s" % (i.address, i.mnemonic, i.op_str))
    print()