import struct, collections

P = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
d = open(P, "rb").read()

rp, rs = 0x3D6800, 0xE0E800
n = min(rs // 4, 400000)

be = collections.Counter()
sw = collections.Counter()
for i in range(n):
    o = rp + i * 4
    w, = struct.unpack_from(">I", d, o)
    be[w >> 26] += 1
    sw[struct.unpack(">I", struct.pack(">I", w).replace(b"", b"")[:4][::-1])[0] >> 26] += 1

print("first %d words of .text (raw 0x%X)" % (n, rp))
print()
print("%-8s %10s %10s" % ("opcode", "as-is(BE)", "byte-swapped"))
for op in (0x48, 0x4B, 0x18, 0x40, 0x0F, 0x3C, 0x38):
    print("0x%02X      %10d %10d" % (op, be.get(op, 0), sw.get(op, 0)))

print()
print("as-is  top:", ["0x%02X:%d" % (o, c) for o, c in be.most_common(5)])
print("swapped top:", ["0x%02X:%d" % (o, c) for o, c in sw.most_common(5)])

print()
print("=== landmark: find a KNOWN instruction from the recompiled comments ===")
# sub_8255AE80 recompiles from  // lis r11,-31954  => lis r11, 0x82A5
# lis opcode 15, rD=11, SIMM=0x82A5  => word = (15<<26)|(11<<21)|(0x82A5<<6)
def lis(rd, simm):
    return (15 << 26) | (rd << 21) | (simm & 0xFFFF) << 6
pat = lis(11, 0x82A5)
print("looking for word %08X (lis r11,0x82A5) as-BE: %d occurrences"
      % (pat, d.count(struct.pack(">I", pat))))
print("                        byte-swapped: %d occurrences"
      % d.count(struct.pack(">I", pat)[::-1]))