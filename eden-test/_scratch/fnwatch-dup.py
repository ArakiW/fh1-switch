import re, os, sys

SRC = r"E:/AI/FH1_SWITCH/projects/nro-slimming/src/fh1_switch_main_extdata.cpp"
REG = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default/pinyon_shift_register.cpp"

with open(SRC, "r", encoding="latin-1") as fh:
    src = fh.read()

# isolate the kFnWatch initializer only
i = src.find("static constexpr FnWatch kFnWatch[] = {")
j = src.find("};", i)
body = src[i:j]

rows = []
for m in re.finditer(r'\{\s*"(sub_[0-9A-Fa-f]+)"\s*,\s*"((?:[^"\\]|\\.)*)"\s*\}', body):
    ln = src.count("\n", 0, i + m.start()) + 1
    rows.append((ln, m.group(1), m.group(2)))

print("total rows parsed: %d" % len(rows))

# first-match-wins shadowing, exactly as fh1_pc_sample does
first = {}
shadowed = []
for idx, (ln, name, note) in enumerate(rows):
    if name in first:
        shadowed.append((idx, ln, name, note, first[name]))
    else:
        first[name] = (idx, ln, note)

print()
print("=== SHADOWED (DEAD) ROWS: print as 0 forever ===")
if not shadowed:
    print("  none")
for idx, ln, name, note, (fidx, fln, fnote) in shadowed:
    print("  idx %3d line %5d  %s" % (idx, ln, name))
    print("        DEAD note : %s" % note)
    print("        LIVE row  : idx %d line %d  %s" % (fidx, fln, fnote))

# existence check against the authoritative symbol table
have = set()
pat = re.compile(r'SetFunction\(\s*0x([0-9A-Fa-f]+)\s*,\s*(sub_[0-9A-Fa-f]+)\s*\)')
with open(REG, "r", encoding="latin-1") as fh:
    for line in fh:
        m = pat.search(line)
        if m:
            have.add(m.group(2))

print()
print("=== NAMES WITH NO SYMBOL IN register.cpp (dead-by-nonexistence) ===")
missing = [(ln, n, note) for ln, n, note in rows if n not in have]
if not missing:
    print("  none")
for ln, n, note in missing:
    print("  line %5d  %s   %s" % (ln, n, note))

print()
print("=== INDEX MAP for every row (idx -> name) ===")
for idx, (ln, n, note) in enumerate(rows):
    mark = "DEAD" if any(s[0] == idx for s in shadowed) else "live"
    print("  %3d %s line=%-5d %s" % (idx, mark, ln, n))
