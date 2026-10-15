import io, os, re, glob
GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
files = sorted(glob.glob(os.path.join(GEN, "pinyon_shift_recomp.*.cpp")))
print("in-file control:", sum(io.open(p, encoding="utf-8", errors="replace").read().count("DEFINE_REX_FUNC") for p in files[:10]))
cycle = ["sub_8240AC00","sub_8240AA48","sub_8240A9D8","sub_8240ACB0","sub_8240A7E8",
         "sub_82410630","sub_8240A2F0","sub_82C02CB8","sub_824CEE68","sub_824CA238",
         "sub_824C1608","sub_82E4DFE0","sub_82C0F6C0"]
# guard base 0x83310000 appears as a negative literal -2094137344
GUARD = "-2094137344"
imports = re.compile(r"__imp__(\w+)\s*\(")
bl = re.compile(r"ctx\.lr = 0x[0-9A-Fa-f]+;\s*\n\s*(\w+)\(ctx, base\);")
for w in cycle:
    got=False
    for p in files:
        t = io.open(p, encoding="utf-8", errors="replace").read()
        k = "DEFINE_REX_FUNC(%s)" % w
        if k in t:
            i = t.index(k); j = t.find("\nDEFINE_REX_FUNC(", i+10)
            body = t[i:(j if j>0 else i+9000)]
            calls = re.findall(r"//\s*bl\s+0x([0-9a-f]+)", body)
            imps = sorted(set(imports.findall(body)))
            hasguard = GUARD in body
            # small offsets used against the guard base
            offs = sorted(set(re.findall(r"-4092\(ctx\.r10\.u32\)|-(\d+)\(ctx\.r\d+\.u32\)", body)))
            print("\n%s  (%s, %d lines, guard_base=%s)" % (w, os.path.basename(p), body.count("\n"), hasguard))
            print("   bl targets : %s" % (calls[:10] if calls else "none"))
            if imps: print("   imports    : %s" % imps[:8])
            got=True; break
    if not got: print("\n%s NOT FOUND" % w)
