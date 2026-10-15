import os, re, collections

ROOT = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
OUT = r"E:/AI/FH1_SWITCH/eden-test/_scratch/jobq"
os.makedirs(OUT, exist_ok=True)

TARGETS = ["sub_82A74820", "sub_82A746F8", "sub_82A7A280", "sub_82A75328", "sub_82A73840"]
DEF = re.compile(r'DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]{8})\)')

files = [f for f in os.listdir(ROOT) if f.startswith("pinyon_shift_recomp.") and f.endswith(".cpp")]
files.sort(key=lambda s: (len(s), s))

names = set(t.lower() for t in TARGETS)
refs = collections.defaultdict(list)   # name -> [(file, line, kind)]
bodies = {}

for fn in files:
    path = os.path.join(ROOT, fn)
    with open(path, "rb") as fh:
        data = fh.read().decode("latin-1")
    low = data.lower()
    if not any(n in low for n in names):
        continue
    # definition boundaries in this file
    defs = []
    for m in DEF.finditer(data):
        defs.append((data.count("\n", 0, m.start()) + 1, m.group(1)))
    defs.sort()

    def enclosing(line):
        cur = None
        for dl, dn in defs:
            if dl <= line:
                cur = dn
            else:
                break
        return cur

    lines = data.split("\n")
    for t in TARGETS:
        pat = re.compile(r'\b%s\s*\(' % t, re.I)
        for i, L in enumerate(lines):
            if not pat.search(L):
                continue
            # classify: definition line is  DEFINE_REX_FUNC(name) {
            if L.strip().startswith("DEFINE_REX_FUNC("):
                refs[t].append((fn, i + 1, "DEF"))
                bodies[t] = (fn, i + 1)
            else:
                refs[t].append((fn, i + 1, "ref in %s" % enclosing(i + 1)))

print("=== REFERENCE SUMMARY (all are textual refs in recompiled source) ===")
for t in TARGETS:
    r = refs[t]
    print("\n### %s : %d textual references" % (t, len(r)))
    for fn, ln, kind in r[:12]:
        print("   %-28s %-6d %s" % (fn.replace("pinyon_shift_recomp.", "r").replace(".cpp", ""), ln, kind))
    if len(r) > 12:
        print("   ... +%d more" % (len(r) - 12))

# dump bodies
for t, (fn, ln) in bodies.items():
    lines = open(os.path.join(ROOT, fn), "rb").read().decode("latin-1").split("\n")
    depth = 0
    started = False
    out = []
    for i in range(ln - 1, min(len(lines), ln + 400)):
        L = lines[i]
        out.append("%d\t%s" % (i + 1, L))
        for ch in L:
            if ch == "{":
                depth += 1; started = True
            elif ch == "}":
                depth -= 1
        if started and depth <= 0:
            break
    p = os.path.join(OUT, "%s__%s.txt" % (t, fn.replace("pinyon_shift_recomp.", "r").replace(".cpp", "")))
    open(p, "w", encoding="utf-8", newline="\n").write("\n".join(out) + "\n")
    print("\nwrote %s (%d lines)" % (p, len(out)))