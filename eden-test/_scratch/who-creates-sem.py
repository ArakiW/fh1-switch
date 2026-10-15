import struct
from capstone import *

P = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
d = open(P, "rb").read()
DELTA = 0x82000000
md = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN); md.skipdata = True

def show(g, n, label):
    fo = g - DELTA
    print("=== %s  guest %08X ===" % (label, g))
    k = 0
    for ins in md.disasm(d[fo:fo+n*4], g):
        print("   %08X  %-9s %s" % (ins.address, ins.mnemonic, ins.op_str))
        k += 1
        if k >= n: break
    print()

show(0x82C01038, 40, "sub_82C01038  (第4次初始化调用，紧邻那个等待)")
show(0x82C00F80, 30, "sub_82C00F80  (第3次)")

print("=== 反汇编里出现的所有客机地址常量，看有没有 0x832E6404 ===")
for g, lbl in ((0x82C01038, "82C01038"), (0x82C00F80, "82C00F80"),
               (0x82D6AE08, "82D6AE08"), (0x82C01E88, "82C01E88")):
    fo = g - DELTA
    hits = []
    for i in range(0, 160*4, 4):
        w, = struct.unpack_from(">I", d, fo + i)
        if w == 0x832E6404:
            hits.append(g + i)
    print("   %s : 0x832E6404 literal at %s" % (lbl, [hex(x) for x in hits] if hits else "none"))