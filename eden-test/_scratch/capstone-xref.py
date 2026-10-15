import collections
from capstone import *

P = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
d = open(P, "rb").read()
DELTA = 0x823E0000 - 0x0800000
CODE_LO, CODE_HI = 0x0800000, 0x0800000 + 0xE0F59C

md = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN)
md.detail = True
# Capstone STOPS at the first undecodable word by default. Over a real .text
# that happens within the first kilobyte (padding, data-in-code, uninitialised
# words), which is why a whole-region scan decoded only 271 instructions.
# skipdata makes it emit a .byte for those and keep going.
md.skipdata = True

WANT = {
    0x82A81080: "CONTROL-1  实测被调 210,160 次",
    0x82CFC648: "CONTROL-2  实测被调 9,708 次",
    0x8255AE80: "TARGET sub_8255AE80 (INFINITE 等待)",
    0x82A7C738: "TARGET sub_82A7C738 (静态初始化表执行器)",
    0x82A74820: "TARGET sub_82A74820 (生产者)",
    0x823E91C0: "TARGET sub_823E91C0 (薄等待包装)",
}
hits = collections.defaultdict(list)
calls = collections.Counter()
n = 0

for ins in md.disasm(d[CODE_LO:CODE_HI], CODE_LO + DELTA):
    n += 1
    m = ins.mnemonic
    if m in ("bl", "b", "bctrl", "blrl"):
        # capstone already resolved the absolute target for us
        op = ins.op_str
        tgt = None
        try:
            t = op.split(",")[-1].strip()
            if t.startswith("0x"):
                tgt = int(t, 16)
        except Exception:
            pass
        if tgt is None:
            continue
        if m == "bl":
            calls[tgt] += 1
            if tgt in WANT:
                hits[tgt].append(ins.address)

print("instructions decoded: %d" % n)
print("distinct direct 'bl' targets: %d" % len(calls))
print("total direct 'bl' call sites resolved: %d" % sum(calls.values()))
print()
for t, note in WANT.items():
    h = hits[t]
    print("%08X  %-34s bl sites: %d" % (t, note, len(h)))
    for a in h[:15]:
        print("      caller guest %08X   (file+0x%07X)" % (a, a - DELTA))
    print()