import os, re, collections

GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated"
MODS = ("default", "xmedia", "speech")

def s64(v):
    v &= (1 << 64) - 1
    return v - (1 << 64) if v & (1 << 63) else v

TARGETS = {
    0x832E6404: "waited semaphore slot",
    0x832E6450: "init object",
}

# The recompiler emits  lis  as:  ctx.rN.s64 = <sign-extended 32-bit> ;
# and                addi as:  ctx.rM.s64 = ctx.rN.s64 + <offset> ;
# So a `lis` that materialises our target appears as a bare decimal literal.
literals = {s64(t): t for t in TARGETS}
print("searching for these decoded literals:", {k: "0x%08X" % v for k, v in literals.items()})

pat_lis = re.compile(r'ctx\.r(\d+)\.s64\s*=\s*(-?\d+)\s*;')
pat_add = re.compile(r'ctx\.r(\d+)\.s64\s*=\s*ctx\.r(\d+)\.s64\s*\+\s*(-?\d+)\s*;')

files = []
for m in MODS:
    for fn in sorted(os.listdir(os.path.join(GEN, m)), key=lambda s: (len(s), s)):
        if fn.startswith("pinyon_shift_recomp.") and fn.endswith(".cpp"):
            files.append((m, fn))

lis_hits = collections.defaultdict(list)
for mod, fn in files:
    p = os.path.join(GEN, mod, fn)
    with open(p, "r", encoding="latin-1") as fh:
        lines = fh.read().split("\n")
    for i, L in enumerate(lines):
        m = pat_lis.search(L)
        if not m:
            continue
        v = int(m.group(2))
        for lit, tgt in literals.items():
            if v == lit:
                lis_hits[tgt].append((mod, fn, i + 1, int(m.group(1)), L.strip()))

# A `lis` never holds the final address: it holds the top 16 bits, and the
# `addi` supplies the low ones.  sub_8255AE80 is exactly this shape --
#   lis r11,-31954      ->  ctx.r11.s64 = -2094137344   (0x832E0000)
#   addi r31,r11,25604  ->  +25604                      (0x832E6404)
# So search for the (hi, lo) PAIR, not for the address itself.
def pair(t):
    # Compare as UNSIGNED 32 bits.  The recompiler emits the sign-extended form
    # (-2094137344) while t & 0xFFFF0000 is positive (2200829952) -- same bits,
    # different signed representation, and comparing them signed yields 0 hits.
    return t & 0xFFFF0000, t & 0xFFFF

for tgt in TARGETS:
    hi_lit, lo_off = pair(tgt)
    print()
    print("=== target 0x%08X  = lis %d  + addi %d ===" % (tgt, hi_lit, lo_off))
    found = 0
    for mod, fn in files:
        p = os.path.join(GEN, mod, fn)
        with open(p, "r", encoding="latin-1") as fh:
            lines = fh.read().split("\n")
        for i, L in enumerate(lines):
            m = pat_lis.search(L)
            if not m or (int(m.group(2)) & 0xFFFFFFFF) != (hi_lit & 0xFFFFFFFF):
                continue
            r = int(m.group(1))
            for j in range(i, min(len(lines), i + 60)):
                a = pat_add.search(lines[j])
                if a and int(a.group(2)) == r and int(a.group(3)) == lo_off:
                    print("   %s/%s:%d   %s" % (mod, fn.replace("pinyon_shift_recomp.", "r").replace(".cpp", ""), i + 1, L.strip()))
                    print("        -> line %d  %s" % (j + 1, lines[j].strip()))
                    found += 1
                    break
    if not found:
        print("   (no (lis,addi) pair found)")