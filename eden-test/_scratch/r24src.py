import os, re, sys, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from blk2 import read_full, IDX, GEN, MODS

idx = json.load(open(IDX, "r", encoding="utf-8"))

# ---- 1. r24 / r15 assignment sites in sub_824843E8 ----
mod, fn, start, body = read_full("sub_824843E8", idx)
print("=== r24 / r15 assignments inside sub_824843E8 (L%d..%d) ===" % (body[0][0], body[-1][0]))
pat = re.compile(r'ctx\.(r24|r15)\.(?:u64|s64)\s*=')
for i, (ln, L) in enumerate(body):
    if pat.search(L):
        prev = " | ".join(body[j][1].strip()[-42:] for j in range(max(0, i - 3), i))
        print("%6d| %-44s  <- %s" % (ln, L.strip()[:44], prev))
print()

# ---- 2. every textual reference to sub_824A2D88 anywhere in generated tree ----
print("=== textual references to sub_824A2D88 across all generated modules ===")
n = 0
for m_ in MODS:
    d = os.path.join(GEN, m_)
    for f in sorted(os.listdir(d)):
        if not (f.startswith("pinyon_shift_recomp.") and f.endswith(".cpp")):
            continue
        p = os.path.join(d, f)
        for i, L in enumerate(open(p, "r", encoding="latin-1").read().split("\n")):
            if "sub_824A2D88" in L:
                n += 1
                print("%s/%s:%d| %s" % (m_, f, i + 1, L.strip()[:130]))
print("  total = %d" % n)
