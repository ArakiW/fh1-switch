import io, os, re, glob
GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
files = sorted(glob.glob(os.path.join(GEN, "pinyon_shift_recomp.*.cpp")))
print("in-file control:", sum(io.open(p, encoding="utf-8", errors="replace").read().count("DEFINE_REX_FUNC") for p in files[:10]))
for w in ["sub_82A81080","sub_82A810A0","sub_82A83318"]:
    for p in files:
        t = io.open(p, encoding="utf-8", errors="replace").read()
        k = "DEFINE_REX_FUNC(%s)" % w
        if k in t:
            i = t.index(k); j = t.find("\nDEFINE_REX_FUNC(", i+10)
            body = t[i:(j if j>0 else i+6000)]
            print("\n" + "="*72)
            print("%s  (%s, %d lines)" % (w, os.path.basename(p), body.count("\n")))
            print("="*72)
            print(body[:2600])
            break
