import os, re, sys

GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated"
MODS = ("default", "xmedia", "speech")

OFF = re.compile(r'(-204[0-9])\((r\d+|r1)\)')
LIS = re.compile(r'// lis (r\d+),(-31966|-31954|-31952|-31928|-31932)')

hits = []
for mod in MODS:
    d = os.path.join(GEN, mod)
    for fn in sorted(os.listdir(d)):
        if not (fn.startswith("pinyon_shift_recomp.") and fn.endswith(".cpp")):
            continue
        p = os.path.join(d, fn)
        lines = open(p, "r", encoding="latin-1").read().split("\n")
        for i, L in enumerate(lines):
            m = OFF.search(L)
            if not m:
                continue
            # look back up to 30 lines for the matching lis of the same base reg
            base = m.group(2)
            found = None
            for j in range(i - 1, max(-1, i - 30), -1):
                lm = LIS.search(lines[j])
                if lm and lm.group(1) == base:
                    found = (j + 1, lm.group(0))
                    break
            hits.append((mod, fn, i + 1, m.group(1), base, found, L.strip()[:120]))

print("OFFSET-MATCHED ACCESSES (offset -2040..-2049): %d" % len(hits))
for mod, fn, ln, off, base, found, raw in hits:
    print("%s/%s:%d  %s(%s)  base-from=%s" % (mod, fn, ln, off, base, found))
    print("      %s" % raw)
print()

# specifically: who STORES to the -2044 slot?
print("=" * 70)
print("STORES (stb/stw) at offset -2044 (the spin flag 0x8321F804):")
n = 0
for mod, fn, ln, off, base, found, raw in hits:
    if off == "-2044" and raw.strip().startswith("// st"):
        n += 1
        print("%s/%s:%d | %s" % (mod, fn, ln, raw))
print("  count = %d" % n)
