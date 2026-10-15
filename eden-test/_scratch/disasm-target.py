import struct
from capstone import *

P = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
d = open(P, "rb").read()
DELTA = 0x82000000

md = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN)
md.skipdata = True

def disasm(guest, n=70, label=""):
    fo = guest - DELTA
    if fo < 0 or fo + 4 > len(d):
        print("%s: file offset out of range" % label); return
    print("=== %s  guest %08X (file+0x%07X) ===" % (label, guest, fo))
    k = 0
    for ins in md.disasm(d[fo:fo + n*4], guest):
        print("   %08X  %-10s %s" % (ins.address, ins.mnemonic, ins.op_str))
        k += 1
        if k >= n: break
    print()

disasm(0x82A7C738, 60, "sub_82A7C738  静态初始化表执行器")
disasm(0x8255AE80, 45, "sub_8255AE80  无限等待那个")

# what table does sub_8255AE80's callee region point at?
print("=== the 11-entry table, with guest addresses ===")
T = 0x832968B4
for i in range(-2, 14):
    g = T + i*4
    v, = struct.unpack_from(">I", d, g - DELTA)
    print("   %08X  %08X%s" % (g, v, "  <== sub_82A74820" if v == 0x82A74820 else ""))