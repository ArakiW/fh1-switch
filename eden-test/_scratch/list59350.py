import io, os, re, glob
GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
files = sorted(glob.glob(os.path.join(GEN, "pinyon_shift_recomp.*.cpp")))
print("in-file control:", sum(io.open(p, encoding="utf-8", errors="replace").read().count("DEFINE_REX_FUNC") for p in files[:10]))
w = "sub_82C59350"
for p in files:
    t = io.open(p, encoding="utf-8", errors="replace").read()
    k = "DEFINE_REX_FUNC(%s)" % w
    if k in t:
        i = t.index(k); j = t.find("\nDEFINE_REX_FUNC(", i+10)
        body = t[i:(j if j>0 else i+9000)]
        print("FULL BODY of %s (%d lines)" % (w, body.count("\n")))
        print(body)
        # what offsets does it touch relative to r11 / r10?
        offs = re.findall(r"REX_(?:LOAD|STORE)_U\d+\(\s*ctx\.r(\d+)\.u32\s*\+\s*(-?\d+)", body)
        print()
        print("offsets touched, per base register:")
        from collections import defaultdict
        d = defaultdict(set)
        for r,o in offs: d[r].add(int(o))
        for r in sorted(d):
            print("   r%s: %s" % (r, sorted(d[r])))
        break
