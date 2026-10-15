import collections
from capstone import *

P = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
d = open(P, "rb").read()
DELTA = 0x82000000
CODE_LO, CODE_HI = 0x3E0000, 0x3E0000 + 0xE0F59C

md = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN)
md.skipdata = True

NEEDLES = ("0x832e6404", "0x832e6400", "0x832e6450")
found = collections.defaultdict(list)
stores = collections.Counter()

for ins in md.disasm(d[CODE_LO:CODE_HI], CODE_LO + DELTA):
    m = ins.mnemonic
    if m.startswith("st"):
        stores[m] += 1
    ops = ins.op_str.lower()
    for nd in NEEDLES:
        if nd in ops:
            found[nd].append((ins.address, m, ins.op_str))

print("store mnemonics seen:", dict(stores.most_common(8)))
print()
for nd, lst in found.items():
    print("=== references to %s : %d ===" % (nd, len(lst)))
    for a, m, o in lst[:30]:
        print("   %08X  %-9s %s" % (a, m, o))
    print()

# Also: which single instruction writes an address whose low 16 bits are 0x6404
# against a base built by lis/addi?  Cheap heuristic: report every lis/addi pair
# landing on 0x832E6000..0x832E6500.
print("=== any instruction whose immediate looks like 0x6404/0x6400/0x6450 ===")
c = 0
for ins in md.disasm(d[CODE_LO:CODE_HI], CODE_LO + DELTA):
    o = ins.op_str.lower()
    if "0x6404" in o or "0x6400" in o or "0x6450" in o:
        print("   %08X  %-9s %s" % (ins.address, ins.mnemonic, ins.op_str))
        c += 1
        if c > 40:
            print("   ..."); break