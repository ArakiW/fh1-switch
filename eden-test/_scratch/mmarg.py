import io, os, re, glob
from collections import Counter
GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
files = sorted(glob.glob(os.path.join(GEN, "pinyon_shift_recomp.*.cpp")))
ctrl = sum(io.open(p, encoding="utf-8", errors="replace").read().count("DEFINE_REX_FUNC") for p in files[:20])
print("in-file control (20 TUs): DEFINE_REX_FUNC = %d" % ctrl)
if ctrl == 0: raise SystemExit("extractor broken")
print()

# what ARGUMENT SHAPE does codegen pass to REX_MM_* ?
arg_s64 = re.compile(r"REX_MM_(?:LOAD|STORE)_U(?:8|16|32|64)\(\s*ctx\.r\d+\.s64")
arg_u32 = re.compile(r"REX_MM_(?:LOAD|STORE)_U(?:8|16|32|64)\(\s*ctx\.r\d+\.u32")
arg_ex  = re.compile(r"REX_MM_(?:LOAD|STORE)_U(?:8|16|32|64)\(\s*(?!ctx\.r\d+\.(?:s64|u32))([A-Za-z_][A-Za-z0-9_]*)")

c64 = cu = ce = 0
other = Counter(); samples = []
for p in files:
    t = io.open(p, encoding="utf-8", errors="replace").read()
    c64 += len(arg_s64.findall(t)); cu += len(arg_u32.findall(t))
    for m in arg_ex.finditer(t):
        other[m.group(1)] += 1
        if len(samples) < 8:
            samples.append(t[max(0,m.start()-70):m.end()+40].replace("\n"," | "))
    c64 -= 0

print("REX_MM_* called with ctx.rN.s64 : %d" % c64)
print("REX_MM_* called with ctx.rN.u32 : %d" % cu)
print("REX_MM_* called with other exprs:")
for k,v in other.most_common(10):
    print("    %-24s %d" % (k, v))
print()
for s in samples: print("   "+s); print()
