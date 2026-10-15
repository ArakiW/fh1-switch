import os, re, struct

GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
IMG = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"

# 1) find the recompiled source of sub_823E0000 and show its first real instruction
def body_of(name, limit=60):
    pat = re.compile(r'DEFINE_REX_FUNC\(%s\)' % re.escape(name))
    for fn in sorted(os.listdir(GEN), key=lambda s: (len(s), s)):
        if not (fn.startswith("pinyon_shift_recomp.") and fn.endswith(".cpp")):
            continue
        p = os.path.join(GEN, fn)
        with open(p, "rb") as fh:
            data = fh.read().decode("latin-1")
        m = pat.search(data)
        if not m:
            continue
        lines = data.split("\n")
        start = data.count("\n", 0, m.start()) + 1
        return fn, start, lines[start - 1:start - 1 + limit]
    return None, None, None

fn, start, lines = body_of("sub_823E0000")
print("=== sub_823E0000 at %s line %d ===" % (fn, start))
for L in lines[:40]:
    print("   " + L[:120])
    if "// blr" in L or "// b " in L:
        break