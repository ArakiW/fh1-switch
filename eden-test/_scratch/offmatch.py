import io, os, re, glob
from collections import defaultdict
GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
files = sorted(glob.glob(os.path.join(GEN, "pinyon_shift_recomp.*.cpp")))
ctrl = sum(io.open(p, encoding="utf-8", errors="replace").read().count("DEFINE_REX_FUNC") for p in files[:10])
print("in-file control:", ctrl)
FAULT = {0x00,0x10,0x18,0x28,0x30,0x38,0x40,0x48}
cycle = ["sub_8240AC00","sub_8240AA48","sub_8240A9D8","sub_8240ACB0","sub_8240A7E8",
         "sub_82410630","sub_8240A2F0","sub_82C02CB8","sub_824CEE68","sub_824CA238",
         "sub_824C1608","sub_82E4DFE0","sub_82C0F6C0"]
ACCESS = re.compile(r"REX_(?:LOAD|STORE)_U(?:8|16|32|64)\(\s*(?:ea|ctx\.r\d+\.u32)\s*\+\s*(-?\d+)")
best=None
for w in cycle:
    for p in files:
        t = io.open(p, encoding="utf-8", errors="replace").read()
        k = "DEFINE_REX_FUNC(%s)" % w
        if k in t:
            i = t.index(k); j = t.find("\nDEFINE_REX_FUNC(", i+10)
            body = t[i:(j if j>0 else i+20000)]
            offs = sorted({int(x)&0xFFFF for x in ACCESS.findall(body)})
            hits = FAULT & set(offs)
            mark = "  <== matches %d/8 fault offsets" % len(hits) if hits else ""
            print("%-16s %3d access sites  offsets=%s%s" % (w, len(ACCESS.findall(body)), offs[:24], mark))
            if best is None or len(hits) > best[0]:
                best = (len(hits), w, offs)
            break
print()
print("best match:", best[1] if best else None, "with", best[0] if best else 0, "of 8 fault offsets")
print("fault offsets we must explain:", sorted(hex(x) for x in FAULT))
