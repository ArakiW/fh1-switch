import io, os, re, glob
from collections import Counter
GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
files = sorted(glob.glob(os.path.join(GEN, "pinyon_shift_recomp.*.cpp")))
print("recomp TUs: %d  (positive control)" % len(files))

# What memory-access shapes does the generated code actually use?
pats = {
  "TranslateVirtual":      re.compile(r"TranslateVirtual"),
  "TranslatePhysical":     re.compile(r"TranslatePhysical"),
  "load_and_swap":         re.compile(r"load_and_swap"),
  "store_and_swap":        re.compile(r"store_and_swap"),
  "mem->Read":             re.compile(r"->Read(?:8|16|32|64)?\s*\("),
  "mem->Write":            re.compile(r"->Write(?:8|16|32|64)?\s*\("),
  "ReadVirtual":           re.compile(r"ReadVirtual"),
  "WriteVirtual":          re.compile(r"WriteVirtual"),
  "LoadVirtual":           re.compile(r"LoadVirtual"),
  "StoreVirtual":          re.compile(r"StoreVirtual"),
  "ctx.rN.s64 used as ptr":re.compile(r"\(\s*(?:u8|uint8_t|std::uint8_t)\s*\*\s*\)\s*&?\s*ctx\.r\d+\.s64"),
  "&ctx.rN.s64":           re.compile(r"&ctx\.r\d+\.s64"),
}
cnt = Counter()
sample = {}
for p in files:
    with io.open(p, encoding="utf-8", errors="replace") as f:
        t = f.read()
    for k, rx in pats.items():
        n = len(rx.findall(t))
        if n:
            cnt[k] += n
            if k not in sample:
                i = t.find(rx.pattern.split("(")[0])
                m = rx.search(t)
                if m:
                    s = max(0, m.start()-90)
                    sample[k] = t[s:m.end()+90].replace("\n", " | ")
print()
for k, v in cnt.most_common():
    print("  %-24s %10d" % (k, v))
print()
print("sample call shapes:")
for k, s in sample.items():
    print("  [%s]" % k)
    print("      ...%s..." % s)
