import io, re, os

REG = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default/pinyon_shift_register.cpp"
SETFN = re.compile(r"SetFunction\(\s*(0x[0-9A-Fa-f]+)\s*,\s*([A-Za-z_][A-Za-z0-9_]*)\s*\)")

# addresses seen as lr in the main-thread dumps -> find the owning registered name
TARGETS = [0x82C06CB4, 0x82C01E0C, 0x82CFC6C4, 0x82CFC6A4, 0x82CFC6B4,
           0x82CC6094, 0x82CFCF10, 0x82CFCF24, 0x82C06AF8, 0x82CFCED8,
           0x82CFC620]

byaddr = {}
rows = []
with io.open(REG, "r", encoding="utf-8", errors="replace") as f:
    for line in f:
        m = SETFN.search(line)
        if not m:
            continue
        a = int(m.group(1), 16)
        nm = m.group(2)
        rows.append((a, nm))
        byaddr.setdefault(a, nm)

rows.sort()
print("registered addresses:", len(rows), " min=%08X max=%08X" % (rows[0][0], rows[-1][0]))
print()
for t in TARGETS:
    exact = byaddr.get(t)
    # nearest registered entry at or below
    lo = None
    for a, nm in rows:
        if a <= t:
            lo = (a, nm)
        else:
            break
    if exact:
        print("%08X  EXACT -> %s" % (t, exact))
    elif lo:
        print("%08X  no exact; nearest below %08X -> %s   (delta +0x%X)"
              % (t, lo[0], lo[1], t - lo[0]))
    else:
        print("%08X  nothing at or below" % t)