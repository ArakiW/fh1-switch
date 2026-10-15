import collections
from capstone import *

P = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
d = open(P, "rb").read()
CODE_LO, CODE_HI = 0x0800000, 0x0800000 + 0xE0F59C
DELTA = 0x81BE0000

md = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN)
md.skipdata = True

bl = collections.Counter()
mnemonics = collections.Counter()
for ins in md.disasm(d[CODE_LO:CODE_HI], CODE_LO + DELTA):
    mnemonics[ins.mnemonic] += 1
    if ins.mnemonic in ("bl", "blr", "bctr", "bctrl"):
        if ins.mnemonic == "bl":
            t = ins.op_str.split(",")[-1].strip()
            if t.startswith("0x"):
                try:
                    bl[int(t, 16)] += 1
                except ValueError:
                    pass

print("top mnemonics:", mnemonics.most_common(8))
print("distinct bl targets:", len(bl), " total bl:", sum(bl.values()))
print("blr count:", mnemonics.get("blr", 0), " bctrl:", mnemonics.get("bctrl", 0))
print()
WANT = [0x82A81080, 0x82CFC648, 0x8255AE80, 0x82A7C738, 0x82A74820, 0x823E91C0,
        0x82A746F8, 0x82A7A280]
keys = sorted(bl)
import bisect
for t in WANT:
    i = bisect.bisect_left(keys, t)
    near = keys[i:i+3]
    print("%08X  bl_sites=%-5d   nearest targets: %s"
          % (t, bl.get(t, 0), " ".join("%08X" % x for x in near)))