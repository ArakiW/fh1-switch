import collections
from capstone import *

P = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
d = open(P, "rb").read()
DELTA = 0x82000000
CODE_LO, CODE_HI = 0x3E0000, 0x3E0000 + 0xE0F59C
TARGETS = {0x832E6404: "waited semaphore slot", 0x832E6450: "init object"}

md = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN)
md.skipdata = True

# Track only registers materialised by lis/addi/ori within a short window.
# This is deliberately narrow: it can MISS writers, but a hit is real.
hits = collections.defaultdict(list)
win = 40          # instructions a lis stays valid
reg = {}          # reg -> (value, instruction index)
seq = 0

def s32(v):
    return v - (1 << 32) if v & 0x80000000 else v

for ins in md.disasm(d[CODE_LO:CODE_HI], CODE_LO + DELTA):
    m, o = ins.mnemonic, ins.op_str
    parts = [x.strip() for x in o.split(",")]
    seq += 1

    if m == "lis" and len(parts) >= 2:
        try:
            r = int(parts[0].lstrip("r"))
            v = s32((int(parts[1], 0) & 0xFFFF) << 16) & 0xFFFFFFFF
            reg[r] = (v, seq)
        except ValueError:
            pass
        continue

    if m in ("addi", "addis", "ori", "lis") and len(parts) >= 2:
        try:
            r = int(parts[0].lstrip("r"))
            base = int(parts[1].lstrip("r"))
            imm = int(parts[2], 0) if len(parts) > 2 else 0
        except ValueError:
            continue
        if m == "ori" and base in reg and seq - reg[base][1] <= win:
            reg[r] = ((reg[base][0] | imm) & 0xFFFFFFFF, seq)
        elif m == "addi" and base in reg and seq - reg[base][1] <= win:
            reg[r] = ((reg[base][0] + imm) & 0xFFFFFFFF, seq)
        elif m == "addis" and base in reg and seq - reg[base][1] <= win:
            reg[r] = ((reg[base][0] + (imm << 16)) & 0xFFFFFFFF, seq)
        else:
            reg.pop(r, None)
        continue

    # any store whose computed base lands on a target
    if m.startswith("st"):
        for r, (v, age) in list(reg.items()):
            if seq - age > win:
                continue
            for t in TARGETS:
                if v == t:
                    hits[t].append((ins.address, m, o))
    # keep the map small
    for r, (v, age) in list(reg.items()):
        if seq - age > win:
            del reg[r]

print("=== stores landing on a tracked target ===")
for t, lst in hits.items():
    print("%08X (%s): %d" % (t, TARGETS[t], len(lst)))
    for a, m, o in lst[:25]:
        print("   %08X  %-9s %s" % (a, m, o))
    print()