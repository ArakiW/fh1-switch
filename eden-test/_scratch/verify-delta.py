import re, collections
P = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
d = open(P, "rb").read()
N = len(d)
DELTA = 0x81BE0000

# 1) Self-verify DELTA against a landmark we can PROVE.
#    sub_82A81080's recompiled body contains:  // lis r11,-31966 ; ctx.r11.s64 = -2094923776
#    -2094923776 as u32 = 0x82A50000? no -- it is the SIMM, so lis r11, 0x82A5
#    PPC lis: opcode 15 (0x3C), rD in bits 21..25, SIMM in bits 6..20
def lis(rd, simm):
    return (15 << 26) | ((rd & 31) << 21) | ((simm & 0xFFFF) << 6)
w = lis(11, 0x82A5)
pat = w.to_bytes(4, "big")
print("landmark lis r11,0x82A5 = %s" % pat.hex().upper())
hits = [m.start() for m in re.finditer(re.escape(pat), d)]
print("  occurrences: %d" % len(hits))
for fo in hits[:10]:
    g = fo + DELTA
    print("     file+0x%07X  ->  guest %08X" % (fo, g))
if hits:
    # sub_8255AE80 begins with exactly this lis; so its file offset should map to 0x8255AE80
    for fo in hits:
        print("     implied DELTA if this is sub_8255AE80's first insn: %08X" % (0x8255AE80 - fo))

print()
print("=== where do the 10 data occurrences of 0x82A74820 sit? ===")
import struct
pat4 = struct.pack(">I", 0x82A74820)
pos, all_h = [], []
i = d.find(pat4)
while i >= 0:
    all_h.append(i); i = d.find(pat4, i + 1)
print("total occurrences: %d" % len(all_h))
for h in all_h:
    # what is the 4-word neighbourhood?
    pre = struct.unpack_from(">II", d, h - 8) if h >= 8 else (0, 0)
    post = struct.unpack_from(">II", d, h + 4) if h + 8 <= N else (0, 0)
    print("   file+0x%07X   pre=[%08X %08X]  post=[%08X %08X]"
          % (h, pre[0], pre[1], post[0], post[1]))

print()
print("=== is the 46,568-word walk table (guest 0x831F0010) findable as a guest addr literal? ===")
for t in (0x831F0010, 0x8321D7B0, 0x820CD7B4):
    c = d.count(struct.pack(">I", t))
    print("   %08X appears %d time(s) in the image" % (t, c))