import io, os, re, glob
GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
files = sorted(glob.glob(os.path.join(GEN, "pinyon_shift_recomp.*.cpp")))
print("in-file control:", sum(io.open(p, encoding="utf-8", errors="replace").read().count("DEFINE_REX_FUNC") for p in files[:10]))
for w in ["sub_82C0F6C0","sub_8240A2F0","sub_82C59350","sub_82C02AF8","sub_82CF6920"]:
    for p in files:
        t = io.open(p, encoding="utf-8", errors="replace").read()
        k = "DEFINE_REX_FUNC(%s)" % w
        if k in t:
            i = t.index(k); j = t.find("\nDEFINE_REX_FUNC(", i+10)
            body = t[i:(j if j>0 else i+4000)]
            print("\n" + "="*70)
            print(w, " (%s, %d lines)" % (os.path.basename(p), body.count("\n")))
            print("="*70)
            print(body[:1500])
            break
