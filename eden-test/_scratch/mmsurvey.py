import io, os, re, glob
from collections import Counter
GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
files = sorted(glob.glob(os.path.join(GEN, "pinyon_shift_recomp.*.cpp")))
ctrl = sum(io.open(p, encoding="utf-8", errors="replace").read().count("DEFINE_REX_FUNC") for p in files[:20])
print("in-file control (20 TUs): DEFINE_REX_FUNC = %d" % ctrl)
if ctrl == 0: raise SystemExit("extractor broken")
print()

# Which memory macros carry FH1_SWEEP, and which do not?
pats = {
 "REX_LOAD_U8   (HAS sweep)":  re.compile(r"REX_LOAD_U8\s*\("),
 "REX_LOAD_U16  (no sweep)":   re.compile(r"REX_LOAD_U16\s*\("),
 "REX_LOAD_U32  (HAS sweep)":  re.compile(r"REX_LOAD_U32\s*\("),
 "REX_LOAD_U64  (no sweep)":   re.compile(r"REX_LOAD_U64\s*\("),
 "REX_LOAD_STRING (no sweep)":  re.compile(r"REX_LOAD_STRING\s*\("),
 "REX_RAW_ADDR   (no sweep)":   re.compile(r"REX_RAW_ADDR\s*\("),
 "REX_STORE_U8  (no sweep)":   re.compile(r"REX_STORE_U8\s*\("),
 "REX_STORE_U16 (no sweep)":    re.compile(r"REX_STORE_U16\s*\("),
 "REX_STORE_U32 (no sweep)":    re.compile(r"REX_STORE_U32\s*\("),
 "REX_STORE_U64 (no sweep)":    re.compile(r"REX_STORE_U64\s*\("),
 "REX_MM_*      (no sweep)":    re.compile(r"REX_MM_(?:LOAD|STORE)_U(?:8|16|32|64)\s*\("),
 "FH1_SWEEP (direct)":          re.compile(r"FH1_SWEEP\s*\("),
}
cnt = Counter(); sample = {}
for p in files:
    t = io.open(p, encoding="utf-8", errors="replace").read()
    for k, rx in pats.items():
        n = len(rx.findall(t))
        cnt[k] += n
        if n and k not in sample:
            m = rx.search(t)
            if m:
                sample[k] = t[max(0,m.start()-90):m.end()+110].replace("\n"," | ")
for k in pats:
    print("  %-30s %9d" % (k, cnt[k]))
print()
for k in ("REX_LOAD_STRING (no sweep)","REX_RAW_ADDR   (no sweep)","REX_STORE_U32 (no sweep)"):
    if k in sample:
        print("[%s]" % k); print("   ..."+sample[k]+"..."); print()
