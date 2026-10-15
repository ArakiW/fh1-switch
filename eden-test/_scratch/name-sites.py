import os, re

GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
DEFPAT = re.compile(r'DEFINE_REX_FUNC\(([A-Za-z_][A-Za-z0-9_]*)\)')

SITES = [
    ("pinyon_shift_recomp.133.cpp", 3661, "0x832E6404"),
    ("pinyon_shift_recomp.160.cpp", 40656, "0x832E6404"),
    ("pinyon_shift_recomp.176.cpp", 43130, "0x832E6404"),
    ("pinyon_shift_recomp.29.cpp",  42332, "0x832E6450"),
    ("pinyon_shift_recomp.148.cpp", 41591, "0x832E6450"),
]

for fn, ln, what in SITES:
    p = os.path.join(GEN, fn)
    with open(p, "r", encoding="latin-1") as fh:
        lines = fh.read().split("\n")
    name = None
    for i in range(ln - 1, max(-1, ln - 4000), -1):
        m = DEFPAT.search(lines[i])
        if m:
            name = m.group(1)
            break
    print("=" * 74)
    print("%s:%d   touches %s   ->  %s" % (fn.replace("pinyon_shift_recomp.", "r").replace(".cpp", ""), ln, what, name))
    lo = max(0, ln - 3)
    for i in range(lo, min(len(lines), ln + 16)):
        print("   %6d| %s" % (i + 1, lines[i][:130]))
    print()