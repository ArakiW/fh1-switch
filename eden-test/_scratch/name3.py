import io, os, re
REG = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default/pinyon_shift_register.cpp"
names=set(); addr={}
SET=re.compile(r"SetFunction\(\s*(0x[0-9A-Fa-f]+)\s*,\s*([A-Za-z_][A-Za-z0-9_]*)\s*\)")
n=0
with io.open(REG, encoding="utf-8", errors="replace") as f:
    for ln in f:
        if "SetFunction(" in ln: n+=1
        m=SET.search(ln)
        if m: names.add(m.group(2)); addr.setdefault(m.group(2),[]).append(int(m.group(1),16))
print("in-file control: %d SetFunction, %d distinct names" % (n, len(names)))
for k in ["sub_82A81080","sub_82A810A0","sub_82A83318"]:
    if k in names: print("  OK    %-16s entries=%d  %s" % (k, len(addr[k]), [hex(a) for a in addr[k]]))
    else:        print("  MISS  %-16s  <-- DO NOT ADD" % k)
