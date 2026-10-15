import os, re, collections

GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated"
MODULES = ["default", "xmedia", "speech"]
TARGETS = ["sub_82A74820", "sub_82A746F8", "sub_82A7A280", "sub_82A73840", "sub_82A75328"]
DEF = re.compile(r'DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]{8})\)')

names = set(t.lower() for t in TARGETS)
found = collections.defaultdict(list)   # target -> [(module, file, line, kind)]
allfiles = 0

for mod in MODULES:
    d = os.path.join(GEN, mod)
    files = [f for f in os.listdir(d) if f.startswith("pinyon_shift_recomp.") and f.endswith(".cpp")]
    allfiles += len(files)
    for fn in sorted(files, key=lambda s: (len(s), s)):
        with open(os.path.join(d, fn), "rb") as fh:
            data = fh.read().decode("latin-1")
        low = data.lower()
        if not any(n in low for n in names):
            continue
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
                kind = "DEF" if L.strip().startswith("DEFINE_REX_FUNC(") else "ref in %s" % enclosing(i + 1)
                found[t].append((mod, fn.replace("pinyon_shift_recomp.", "r").replace(".cpp", ""), i + 1, kind))

print("scanned %d recomp files across %s" % (allfiles, MODULES))
print()
for t in TARGETS:
    r = found[t]
    print("### %-14s %d references" % (t, len(r)))
    for mod, f, ln, kind in r[:20]:
        print("   %-8s %-6s %-6d %s" % (mod, f, ln, kind))
    if len(r) > 20:
        print("   ... +%d" % (len(r) - 20))
    print()