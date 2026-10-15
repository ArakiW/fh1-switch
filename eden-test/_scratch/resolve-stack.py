import io, re, os

REG = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default/pinyon_shift_register.cpp"
SETFN = re.compile(r"SetFunction\(\s*(0x[0-9A-Fa-f]+)\s*,\s*([A-Za-z_][A-Za-z0-9_]*)\s*\)")

STACK = [0x823E91D4, 0x8255AEE4, 0x82A7C7F0, 0x8255EB74, 0x82A6FD50, 0x82465EF8]

rows = []
with io.open(REG, "r", encoding="utf-8", errors="replace") as f:
    for line in f:
        m = SETFN.search(line)
        if m:
            rows.append((int(m.group(1), 16), m.group(2)))
rows.sort()
print("registered entries:", len(rows))

# positive control: a name we resolved earlier from a different run
CTRL = [0x82A81080, 0x82A75328]
print("\nCONTROL (must resolve to themselves):")
for c in CTRL:
    hit = [n for a, n in rows if a == c]
    print("   %08X -> %s" % (c, hit[0] if hit else "*** NOT FOUND ***"))

# the wait PC itself
print("\n=== the parked PC ===")
for a in [0x82465EF8]:
    ex = [n for x, n in rows if x == a]
    lo = None
    for x, n in rows:
        if x <= a:
            lo = (x, n)
        else:
            break
    print("   %08X exact=%s  nearest-below=%s" % (a, ex[0] if ex else None,
          ("%s (+0x%X)" % (lo[1], a - lo[0])) if lo else None))

print("\n=== main-thread stack, deepest first (return addresses) ===")
for a in STACK:
    ex = [n for x, n in rows if x == a]
    lo = None
    for x, n in rows:
        if x <= a:
            lo = (x, n)
        else:
            break
    label = ex[0] if ex else ((lo[1] + " +0x%X" % (a - lo[0])) if lo else "???")
    kind = "EXACT" if ex else "inside"
    print("   %08X  %-6s %s" % (a, kind, label))