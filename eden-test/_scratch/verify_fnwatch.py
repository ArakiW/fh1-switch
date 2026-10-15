import io, os, re
REG = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default/pinyon_shift_register.cpp"
SRC = r"E:/AI/FH1_SWITCH/projects/nro-slimming/src/fh1_switch_main_extdata.cpp"
names=set(); ctrl=0
SET=re.compile(r"SetFunction\(\s*(0x[0-9A-Fa-f]+)\s*,\s*([A-Za-z_][A-Za-z0-9_]*)\s*\)")
with io.open(REG, encoding="utf-8", errors="replace") as f:
    for ln in f:
        if "SetFunction(" in ln: ctrl+=1
        m=SET.search(ln)
        if m: names.add(m.group(2))
print("in-file control: %d SetFunction lines, %d distinct names" % (ctrl, len(names)))
src = io.open(SRC, encoding="utf-8", errors="replace").read()
print("source bytes: %d ; contains 'struct FnWatch': %s ; contains kFnWatch: %s"
      % (len(src), "struct FnWatch" in src, "kFnWatch" in src))
# simplest robust form: every {"sub_XXXX", "note"} anywhere in the file
allrows = re.findall(r'\{"(sub_[0-9A-Fa-f]+)"', src)
print("raw {'sub_ occurrences in source: %d, distinct: %d" % (len(allrows), len(set(allrows))))
bad = sorted({r for r in allrows if r not in names})
print("symbols NOT in register.cpp: %d" % len(bad))
for b in bad: print("   *** %s" % b)
print("positive control sub_82465EC0 present: %s" % ("sub_82465EC0" in set(allrows)))
print()
print("VERDICT: %s" % ("PASS" if (not bad and "sub_82465EC0" in set(allrows)) else "FAIL"))
