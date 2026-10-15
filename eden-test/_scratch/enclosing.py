import os, re

ROOT = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
DEF = re.compile(r'DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]{8})\)')

def enclosing(fn, lineno):
    path = os.path.join(ROOT, fn)
    with open(path, "rb") as fh:
        data = fh.read().decode("latin-1")
    best = None
    for m in DEF.finditer(data):
        line = data.count("\n", 0, m.start()) + 1
        if line <= lineno:
            best = (m.group(1), line)
        else:
            break
    return best

for fn, ln in [("pinyon_shift_recomp.5.cpp", 28338),
               ("pinyon_shift_recomp.5.cpp", 28406),
               ("pinyon_shift_recomp.123.cpp", 27176)]:
    print("%s:%d  ->  enclosing %s" % (fn, ln, enclosing(fn, ln)))

print()
print("=== call-site context in recomp.5.cpp ===")
path = os.path.join(ROOT, "pinyon_shift_recomp.5.cpp")
lines = open(path, "rb").read().decode("latin-1").split("\n")
for n in range(28310, 28430):
    print("%d\t%s" % (n, lines[n-1][:170]))