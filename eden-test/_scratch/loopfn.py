import io, os, re, glob
GEN = r"E:/AI/FH1_SHIFT"
GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
files = sorted(glob.glob(os.path.join(GEN, "pinyon_shift_recomp.*.cpp")))
print("in-file control:", sum(io.open(p, encoding="utf-8", errors="replace").read().count("DEFINE_REX_FUNC") for p in files[:10]))
want = ["sub_8240AC00","sub_8240AA48","sub_8240A9D8","sub_8240ACB0","sub_82410630","sub_82C02CB8"]
for w in want:
    for p in files:
        t = io.open(p, encoding="utf-8", errors="replace").read()
        k = "DEFINE_REX_FUNC(%s)" % w
        if k in t:
            i = t.index(k)
            j = t.find("\nDEFINE_REX_FUNC(", i+10)
            body = t[i:(j if j>0 else i+2500)]
            print("\n" + "="*72)
            print(w, "  (%s, %d lines)" % (os.path.basename(p), body.count("\n")))
            print("="*72)
            lines = body.split("\n")
            for ln in lines[:34]:
                print("   " + ln)
            break
