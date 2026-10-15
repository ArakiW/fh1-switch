import os, re, collections

REG = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default/pinyon_shift_register.cpp"
print("size:", os.path.getsize(REG))

# SetFunction("name", addr)  -- names come from the XEX symbol table
pat = re.compile(rb'SetFunction\s*\(\s*(0x[0-9a-fA-F]+|\d+)\s*,\s*([A-Za-z_][A-Za-z0-9_]*)')
best = []
mn = None
cnt = 0
by_hi = collections.Counter()
with open(REG, "rb") as fh:
    data = fh.read()
for m in pat.finditer(data):
    cnt += 1
    a = int(m.group(1), 16) if m.group(1).startswith(b"0x") else int(m.group(1))
    nm = m.group(2).decode("latin-1")
    if mn is None or a < mn[1]:
        mn = (nm, a)
    if a < 0x82100000:
        best.append((a, nm))
    by_hi[a >> 24] += 1

print("SetFunction entries parsed:", cnt)
print("MIN address: %08X  %s" % (mn[1], mn[0]))
print()
print("functions with addr < 0x82100000 :", len(best))
for a, n in sorted(best)[:40]:
    print("   %08X  %s" % (a, n))
print()
print("address distribution by 0x??000000:")
for k in sorted(by_hi):
    print("   0x%08Xxxxx : %d" % (k, by_hi[k]))