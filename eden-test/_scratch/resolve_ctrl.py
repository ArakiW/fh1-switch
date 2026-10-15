import io, os, re
REG = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default/pinyon_shift_register.cpp"
want = [0x82A7D528, 0x82A7DD60, 0x82A7E930, 0x82A8AB48, 0x82A8B7AC, 0x82A8DE4C,
        0x82A74820, 0x82A746F8, 0x82A7A280]
SET = re.compile(r"SetFunction\(\s*(0x[0-9A-Fa-f]+)\s*,\s*([A-Za-z_][A-Za-z0-9_]*)\s*\)")
m2s = {}
addr_of = {}
ctrl = 0
with io.open(REG, encoding="utf-8", errors="replace") as f:
    for ln in f:
        if "SetFunction(" in ln: ctrl += 1
        m = SET.search(ln)
        if m:
            a = int(m.group(1), 16)
            m2s.setdefault(m.group(2), []).append(a)
            addr_of.setdefault(a, m.group(2))
print("in-file control: %d SetFunction lines parsed" % ctrl)
print()
print("=== the three POSITIVE-CONTROL targets resolve to: ===")
for a in want[:6]:
    nm = addr_of.get(a)
    print("   0x%08X  %s" % (a, nm if nm else "<<NOT A REGISTERED ENTRY>>"))
print()
print("=== the three watched absentees: ===")
for a in want[6:]:
    nm = addr_of.get(a)
    ent = m2s.get(nm, []) if nm else []
    print("   0x%08X  %s   entries=%d" % (a, nm if nm else "<<none>>", len(ent)))
