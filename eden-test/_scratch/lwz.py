import io, os, re, glob
from collections import Counter
GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
files = sorted(glob.glob(os.path.join(GEN, "pinyon_shift_recomp.*.cpp")))

# in-file control first
ctrl = sum(open(p, encoding="utf-8", errors="replace").read().count("DEFINE_REX_FUNC") for p in files[:20])
print("in-file control (first 20 TUs): DEFINE_REX_FUNC = %d" % ctrl)
if ctrl == 0:
    raise SystemExit("extractor broken")
print()

# lwz rD, off(rA)  -> the load-word lowering, and whatever it dereferences
lwz = re.compile(r"//\s*lwz\s+(r\d+),(-?\d+)\((r\d+)\)[^\n]*\n((?:[^\n]*\n){0,4}?)")
sw  = re.compile(r"//\s*stw\s+(r\d+),(-?\d+)\((r\d+)\)[^\n]*\n((?:[^\n]*\n){0,4}?)")

n = 0
bodies = []
for p in files:
    with io.open(p, encoding="utf-8", errors="replace") as f:
        t = f.read()
    for m in lwz.finditer(t):
        n += 1
        if len(bodies) < 14:
            bodies.append(m.group(0).replace("\n"," | "))
print("lwz lowerings found: %d" % n)
print()
for b in bodies:
    print("  " + b)
    print()
