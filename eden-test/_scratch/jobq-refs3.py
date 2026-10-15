import os, re, collections

GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated"
MODULES = ["default", "xmedia", "speech"]
TARGETS = ["sub_82A74820", "sub_82A746F8", "sub_82A7A280", "sub_82A73840", "sub_82A75328"]
DEF = re.compile(r'DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]{8})\)')

# bare token match -- catches BOTH `NAME(ctx, base);` and `DEFINE_REX_FUNC(NAME)`
TOK = {t: re.compile(r'\b%s\b' % t, re.I) for t in TARGETS}

found = collections.defaultdict(list)
allfiles = 0
for mod in MODULES:
    d = os.path.join(GEN, mod)
    for fn in sorted(os.listdir(d), key=lambda s: (len(s), s)):
        if not (fn.startswith("pinyon_shift_recomp.") and fn.endswith(".cpp")):
            continue
        allfiles += 1
        with open(os.path.join(d, fn), "rb") as fh:
            data = fh.read().decode("latin-1")
        low = data.lower()
        if not any(t.lower() in low for t in TARGETS):
            continue
        defs = sorted((data.count("\n", 0, m.start()) + 1, m.group(1)) for m in DEF.finditer(data))

        def enclosing(line):
            cur = None
            for dl, dn in defs:
                if dl <= line:
                    cur = dn
                else:
                    break
            return cur

        for i, L in enumerate(data.split("\n")):
            for t, pat in TOK.items():
                if not pat.search(L):
                    continue
                s = L.strip()
                if s.startswith("DEFINE_REX_FUNC("):
                    kind = "*** DEFINITION ***"
                elif re.match(r'^\w+\s*\(ctx,\s*base\)\s*;', s):
                    kind = "call site"
                elif "extern" in s:
                    kind = "decl"
                else:
                    kind = "other: %s" % s[:70]
                found[t].append((mod, fn.replace("pinyon_shift_recomp.", "r").replace(".cpp", ""),
                                 i + 1, kind, enclosing(i + 1)))

print("scanned %d recomp files\n" % allfiles)
for t in TARGETS:
    r = found[t]
    ndef = sum(1 for x in r if x[3].startswith("***"))
    ncall = sum(1 for x in r if x[3] == "call site")
    print("### %-14s total=%-3d defs=%-2d callsites=%d" % (t, len(r), ndef, ncall))
    for mod, f, ln, kind, enc in r[:16]:
        print("   %-8s %-6s %-6d %-12s  in %s" % (mod, f, ln, kind, enc))
    if len(r) > 16:
        print("   ... +%d" % (len(r) - 16))
    print()