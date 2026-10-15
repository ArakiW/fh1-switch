import os, re

GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
IMG = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
DELTA = 0x82000000
d = open(IMG, "rb").read()

pat = re.compile(r'DEFINE_REX_FUNC\(sub_82A7C738\)')
for fn in sorted(os.listdir(GEN), key=lambda s: (len(s), s)):
    if not (fn.startswith("pinyon_shift_recomp.") and fn.endswith(".cpp")):
        continue
    p = os.path.join(GEN, fn)
    with open(p, "rb") as fh:
        data = fh.read().decode("latin-1")
    m = pat.search(data)
    if not m:
        continue
    lines = data.split("\n")
    start = data.count("\n", 0, m.start()) + 1
    body = lines[start - 1:start - 1 + 150]
    break

def u32(v):
    return v & 0xFFFFFFFF

# Simulate the register file over the emitted C++ -- these are already-decoded values.
reg = {}
print("=== decoded constant flow in sub_82A7C738 ===")
for k, L in enumerate(body):
    s = L.strip()
    a = re.match(r'ctx\.r(\d+)\.s64\s*=\s*(-?\d+)\s*;', s)
    if a:
        reg[int(a.group(1))] = u32(int(a.group(2)))
        print("   lis    r%-2s -> 0x%08X" % (a.group(1), reg[int(a.group(1))]))
        continue
    b = re.match(r'ctx\.r(\d+)\.s64\s*=\s*ctx\.r(\d+)\.s64\s*\+\s*(-?\d+)\s*;', s)
    if b:
        dst, src, off = int(b.group(1)), int(b.group(2)), int(b.group(3))
        reg[dst] = u32(reg.get(src, 0) + off)
        print("   addi   r%-2s, %+d -> 0x%08X" % (dst, off, reg[dst]))
        continue
    c = re.match(r'ctx\.r(\d+)\.u64\s*=\s*ctx\.r(\d+)\.u64\s*;\s*$', s)
    if c:
        reg[int(c.group(1))] = reg.get(int(c.group(2)), 0)
        print("   mr     r%-2s, r%s -> 0x%08X" % (c.group(1), c.group(2), reg[int(c.group(1))]))
        continue

print()
print("=== resolved table bounds ===")
for name in ("r10", "r30", "r31"):
    if name in reg:
        print("   %s = 0x%08X" % (name, reg[name]))

lo1, hi1 = reg.get("r30"), reg.get("r10")
if lo1 and hi1:
    a, b = min(lo1, hi1), max(lo1, hi1)
    print("   table #1: 0x%08X .. 0x%08X  (%d bytes)" % (a, b, b - a))
    import struct
    fa = a - DELTA
    print("   contents:")
    for g in range(a, b, 4):
        v, = struct.unpack_from(">I", d, g - DELTA)
        nm = ""
        if 0x823E0000 <= v <= 0x831EF59C:
            nm = "  (code)"
        print("      %08X  %08X%s" % (g, v, nm))