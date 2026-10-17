import os, re, sys
GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated"
MODS = ("default", "xmedia", "speech")

def body(name, span=60):
    pat = re.compile(r'DEFINE_REX_FUNC\(%s\)' % re.escape(name))
    for mod in MODS:
        d = os.path.join(GEN, mod)
        for fn in sorted(os.listdir(d), key=lambda s: (len(s), s)):
            if not (fn.startswith("pinyon_shift_recomp.") and fn.endswith(".cpp")):
                continue
            p = os.path.join(d, fn)
            with open(p, "r", encoding="latin-1") as fh:
                data = fh.read()
            m = pat.search(data)
            if not m:
                continue
            lines = data.split("\n")
            start = data.count("\n", 0, m.start()) + 1
            out = []
            depth, began = 0, False
            for i in range(start - 1, len(lines)):
                L = lines[i]
                out.append("%6d| %s" % (i + 1, L.strip()[:118]))
                for ch in L:
                    if ch == "{": depth += 1; began = True
                    elif ch == "}": depth -= 1
                if began and depth <= 0:
                    break
                if len(out) >= span:
                    out.append("      ... (truncated)")
                    break
            return mod, fn, start, out
    return None, None, None, None

for name in sys.argv[1:]:
    mod, fn, start, out = body(name)
    print("=" * 76)
    if not fn:
        print("%s : NOT FOUND" % name); print(); continue
    print("%s  @  %s line %d" % (name, mod, start))
    for L in out:
        print(L)
    print()
