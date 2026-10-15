import os, re

GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated"
MODS = ["default", "xmedia", "speech"]
PAT = re.compile(r'\bKeCreateThread\b')

for mod in MODS:
    d = os.path.join(GEN, mod)
    for fn in sorted(os.listdir(d), key=lambda s: (len(s), s)):
        if not (fn.startswith("pinyon_shift_recomp.") and fn.endswith(".cpp")):
            continue
        data = open(os.path.join(d, fn), "rb").read().decode("latin-1")
        if not PAT.search(data):
            continue
        lines = data.split("\n")
        for i, L in enumerate(lines):
            if not PAT.search(L):
                continue
            print("=" * 78)
            print("%s/%s:%d" % (mod, fn.replace("pinyon_shift_recomp.", "r").replace(".cpp", ""), i + 1))
            for j in range(max(0, i - 22), min(len(lines), i + 3)):
                mark = ">>" if j == i else "  "
                print("%s %d\t%s" % (mark, j + 1, lines[j][:160]))
            print()