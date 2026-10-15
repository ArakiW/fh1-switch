import io, os, re, glob
GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
files = sorted(glob.glob(os.path.join(GEN, "pinyon_shift_recomp.*.cpp")))
print("in-file control:", sum(io.open(p, encoding="utf-8", errors="replace").read().count("DEFINE_REX_FUNC") for p in files[:10]))
want = ["sub_8240A7E8","sub_8240A2F0","sub_8240A9D8","sub_82410630","sub_82CFCB28"]
found = {}
for p in files:
    t = io.open(p, encoding="utf-8", errors="replace").read()
    for w in want:
        if ("DEFINE_REX_FUNC(%s)" % w) in t:
            i = t.index("DEFINE_REX_FUNC(%s)" % w)
            j = t.find("\nDEFINE_REX_FUNC(", i+10)
            if j < 0: j = i+3000
            found[w] = (os.path.basename(p), t[i:i+min(j-i, 1600)])
print()
for w in want:
    if w in found:
        f, body = found[w]
        print("="*70); print(w, "in", f); print("="*70)
        print(body[:1100])
        print()
    else:
        print(w, "NOT FOUND")
