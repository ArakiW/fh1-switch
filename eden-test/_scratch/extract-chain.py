import os, re

ROOT = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated"
OUT = r"E:/AI/FH1_SWITCH/eden-test/_scratch/blockchain"
os.makedirs(OUT, exist_ok=True)

TARGETS = ["sub_82A7C738", "sub_8255EB08", "sub_8255AE80", "sub_823E91C0", "xstart"]
DEFPAT = re.compile(r'DEFINE_REX_FUNC\(([A-Za-z_][A-Za-z0-9_]*)\)')

# search all three modules
for t in TARGETS:
    pat = re.compile(r'DEFINE_REX_FUNC\(%s\)' % re.escape(t))
    found = False
    for mod in ("default", "xmedia", "speech"):
        d = os.path.join(ROOT, mod)
        for fn in sorted(os.listdir(d), key=lambda s: (len(s), s)):
            if not (fn.startswith("pinyon_shift_recomp.") and fn.endswith(".cpp")):
                continue
            path = os.path.join(d, fn)
            data = open(path, "rb").read().decode("latin-1")
            m = pat.search(data)
            if not m:
                continue
            lines = data.split("\n")
            start = data.count("\n", 0, m.start()) + 1
            depth = 0
            began = False
            out = []
            for i in range(start - 1, min(len(lines), start + 600)):
                L = lines[i]
                out.append("%d\t%s" % (i + 1, L))
                for ch in L:
                    if ch == "{":
                        depth += 1; began = True
                    elif ch == "}":
                        depth -= 1
                if began and depth <= 0:
                    break
            p = os.path.join(OUT, "%s__%s__%s.txt" % (t, mod, fn.replace("pinyon_shift_recomp.", "r").replace(".cpp", "")))
            open(p, "w", encoding="utf-8", newline="\n").write(
                "MODULE %s FILE %s START %d\n" % (mod, fn, start) + "\n".join(out) + "\n")
            print("%-14s %-8s %-6s line %-7d body %-4d -> %s" % (t, mod, fn.replace("pinyon_shift_recomp.", "r"), start, len(out), os.path.basename(p)))
            found = True
            break
        if found:
            break
    if not found:
        print("%-14s *** DEFINE_REX_FUNC NOT FOUND in any module ***" % t)