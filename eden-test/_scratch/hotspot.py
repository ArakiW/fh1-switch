import os, re, io

GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated"
REG = os.path.join(GEN, "default", "pinyon_shift_register.cpp")

# 1) who owns 0x824E6E94?
SETFN = re.compile(r"SetFunction\(\s*(0x[0-9A-Fa-f]+)\s*,\s*([A-Za-z_][A-Za-z0-9_]*)\s*\)")
rows = []
with io.open(REG, "r", encoding="utf-8", errors="replace") as f:
    for line in f:
        m = SETFN.search(line)
        if m:
            rows.append((int(m.group(1), 16), m.group(2)))
rows.sort()
T = 0x824E6E94
print("=== 0x824E6E94 ownership ===")
ex = [n for a, n in rows if a == T]
lo = None
for a, n in rows:
    if a <= T: lo = (a, n)
    else: break
print("  EXACT:", ex)
print("  nearest below:", lo, "offset +0x%X" % (T - lo[0]))
fn = ex[0] if ex else lo[1]
addr = ex[0] and T or lo[0]
print("  enclosing function:", fn, "at %08X" % addr)

# 2) pull its body
DEFPAT = re.compile(r'DEFINE_REX_FUNC\(%s\)' % re.escape(fn))
for mod in ("default", "xmedia", "speech"):
    d = os.path.join(GEN, mod)
    for f2 in sorted(os.listdir(d), key=lambda s: (len(s), s)):
        if not (f2.startswith("pinyon_shift_recomp.") and f2.endswith(".cpp")):
            continue
        data = open(os.path.join(d, f2), "rb").read().decode("latin-1")
        m = DEFPAT.search(data)
        if not m:
            continue
        lines = data.split("\n")
        start = data.count("\n", 0, m.start()) + 1
        depth, began, out = 0, False, []
        for i in range(start - 1, min(len(lines), start + 900)):
            L = lines[i]
            out.append("%d\t%s" % (i + 1, L))
            for ch in L:
                if ch == "{": depth += 1; began = True
                elif ch == "}": depth -= 1
            if began and depth <= 0:
                break
        p = r"E:/AI/FH1_SWITCH/eden-test/_scratch/blockchain/%s__hot.txt" % fn
        open(p, "w", encoding="utf-8", newline="\n").write(
            "MODULE %s FILE %s START %d  (hot addr %08X is +0x%X inside)\n"
            % (mod, f2, start, T, T - addr) + "\n".join(out) + "\n")
        print("  body (%d lines) -> %s" % (len(out), p))
        # mark the hot line
        for k, L in enumerate(out):
            if ("%d\t" % T) in L or ("%x" % (T - addr)).lower() in L.split("\t")[-1].lower():
                print("   HOT LINE:", L[:140])
        raise SystemExit
print("  body not found")