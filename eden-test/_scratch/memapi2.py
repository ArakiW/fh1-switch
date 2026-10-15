import io, os, re, glob
from collections import Counter
GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
files = sorted(glob.glob(os.path.join(GEN, "pinyon_shift_recomp.*.cpp")))

# ---- IN-FILE POSITIVE CONTROL FIRST. If this is 0, every other zero is meaningless.
ctrl = 0
total_bytes = 0
for p in files:
    with io.open(p, encoding="utf-8", errors="replace") as f:
        t = f.read()
    total_bytes += len(t)
    ctrl += t.count("DEFINE_REX_FUNC")
print("IN-FILE POSITIVE CONTROL: DEFINE_REX_FUNC occurrences = %d" % ctrl)
print("bytes actually read = %.1f MB across %d files" % (total_bytes/1048576.0, len(files)))
if ctrl == 0:
    print("VERDICT: extractor is broken -- stop, do not trust any zero below.")
    raise SystemExit(1)
print()

pats = {
  "DEFINE_REX_FUNC":       re.compile(r"DEFINE_REX_FUNC"),
  "ctx.rN.s64 assignment":  re.compile(r"ctx\.r(\d+)\.s64\s*="),
  "ctx.rN.u32":             re.compile(r"ctx\.r\d+\.u32"),
  "&ctx.rN.s64":            re.compile(r"&ctx\.r\d+\.s64"),
  "reinterpret_cast":      re.compile(r"reinterpret_cast"),
  "static_cast":           re.compile(r"static_cast"),
  "mem->":                  re.compile(r"->mem\w*\s*\(|\bmem->"),
  "Translate":              re.compile(r"Translate\w+"),
  "load_and_swap":          re.compile(r"load_and_swap"),
  "store_and_swap":         re.compile(r"store_and_swap"),
}
cnt = Counter(); sample = {}
for p in files:
    with io.open(p, encoding="utf-8", errors="replace") as f:
        t = f.read()
    for k, rx in pats.items():
        n = len(rx.findall(t))
        if n:
            cnt[k] += n
            if k not in sample:
                m = rx.search(t)
                if m:
                    s = max(0, m.start()-100)
                    sample[k] = t[s:m.end()+100].replace("\n"," | ")
print("%-24s %12s" % ("pattern", "occurrences"))
print("-"*38)
for k,v in cnt.most_common():
    print("%-24s %12d" % (k,v))
print()
for k in ("ctx.rN.s64 assignment","mem->","Translate","load_and_swap","store_and_swap"):
    if k in sample:
        print("[%s]" % k)
        print("   ..."+sample[k]+"...")
        print()
