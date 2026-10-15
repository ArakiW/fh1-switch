import os, re
GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"

def show(name, span=45):
    pat = re.compile(r'DEFINE_REX_FUNC\(%s\)' % re.escape(name))
    for fn in sorted(os.listdir(GEN), key=lambda s: (len(s), s)):
        if not (fn.startswith("pinyon_shift_recomp.") and fn.endswith(".cpp")):
            continue
        p = os.path.join(GEN, fn)
        with open(p, "r", encoding="latin-1") as fh:
            data = fh.read()
        m = pat.search(data)
        if not m:
            continue
        lines = data.split("\n")
        start = data.count("\n", 0, m.start()) + 1
        print("=== %s   %s line %d ===" % (name, fn.replace("pinyon_shift_recomp.", "r"), start))
        for i in range(start - 1, min(len(lines), start - 1 + span)):
            s = lines[i].strip()
            print("   %6d| %s" % (i + 1, s[:120]))
            if i > start and "// blr" in s:
                break
        print()
        return
    print("=== %s NOT FOUND ===" % name)

show("sub_82C00E50", 50)