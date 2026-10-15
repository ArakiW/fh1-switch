import os, re, collections

GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated"
MODULES = ["default", "xmedia", "speech"]

# how are these addresses materialised anywhere in the recompiled sources?
ADDRS = {
    "sub_82A74820": 0x82A74820,
    "sub_82A746F8": 0x82A746F8,
    "sub_82A7A280": 0x82A7A280,
    "sub_82A73840": 0x82A73840,
    "sub_82A75328": 0x82A75328,   # positive control: 5 textual call sites
}
PAT = {n: re.compile(r'\b0x%08X\b|\b%08X\b' % (a, a)) for n, a in ADDRS.items()}
PAT_NAME = {n: re.compile(r'\b%s\b' % n) for n in ADDRS}

hits = collections.defaultdict(list)
scanned = 0
for mod in MODULES:
    d = os.path.join(GEN, mod)
    for fn in sorted(os.listdir(d), key=lambda s: (len(s), s)):
        if not (fn.startswith("pinyon_shift_recomp.") and fn.endswith(".cpp")):
            continue
        scanned += 1
        data = open(os.path.join(d, fn), "rb").read().decode("latin-1")
        low = data.lower()
        if not any(n.lower() in low or ("%08x" % a) in low for n, a in ADDRS.items()):
            continue
        for i, L in enumerate(data.split("\n")):
            for n, pat in PAT.items():
                if pat.search(L):
                    hits[n].append((mod, fn.replace("pinyon_shift_recomp.", "r").replace(".cpp", ""),
                                    i + 1, "ADDR  " + L.strip()[:110]))
            for n, pat in PAT_NAME.items():
                if pat.search(L) and "DEFINE_REX_FUNC" not in L:
                    hits[n].append((mod, fn.replace("pinyon_shift_recomp.", "r").replace(".cpp", ""),
                                    i + 1, "NAME  " + L.strip()[:110]))

print("scanned %d recomp files\n" % scanned)
for n in ADDRS:
    h = hits[n]
    print("### %-14s %d non-definition mentions" % (n, len(h)))
    for mod, f, ln, s in h[:14]:
        print("   %-8s %-6s %-6d %s" % (mod, f, ln, s))
    if len(h) > 14:
        print("   ... +%d" % (len(h) - 14))
    print()