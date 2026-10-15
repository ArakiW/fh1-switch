import collections
from capstone import *

P = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
d = open(P, "rb").read()
CODE_LO, CODE_HI = 0x0800000, 0x0800000 + 0xE0F59C
GUEST_LO, GUEST_HI = 0x823E0000, 0x823E0000 + 0xE0F59C

def scan(delta):
    md = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN)
    md.skipdata = True
    tgts = []
    for ins in md.disasm(d[CODE_LO:CODE_HI], CODE_LO + delta):
        if ins.mnemonic == "bl":
            t = ins.op_str.split(",")[-1].strip()
            if t.startswith("0x"):
                try:
                    tgts.append(int(t, 16))
                except ValueError:
                    pass
    return tgts

D0 = 0x823E0000 - CODE_LO
t = scan(D0)
inr = sum(1 for x in t if GUEST_LO <= x < GUEST_HI)
print("DELTA=%08X  bl sites=%d  targets inside guest code range: %d (%.1f%%)"
      % (D0, len(t), inr, 100.0 * inr / max(1, len(t))))
if t:
    t2 = sorted(set(t))
    print("  target min=%08X max=%08X  median=%08X"
          % (t2[0], t2[-1], t2[len(t2)//2]))
    print("  sample targets:", " ".join("%08X" % x for x in t2[:12]))

# If they are clustered somewhere, the implied code base is that cluster's start.
if t2:
    lo, hi = t2[0], t2[-1]
    print()
    print("  implied cluster span: %08X..%08X (%.1f MB)" % (lo, hi, (hi - lo) / 1048576.0))
    print("  => correct DELTA would put that cluster at ~%08X" % GUEST_LO)