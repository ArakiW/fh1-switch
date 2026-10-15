import re, collections

f = r"E:/AI/FH1_SWITCH/eden-test/runs/fnwatch-20261007-150118/eden_log.RUN.txt"
lines = open(f, "r", errors="replace").read().splitlines()
pat = re.compile(r"Unmapped (Read64|Write64)\s+@\s+0x([0-9A-Fa-f]+)(?:\s*=\s*0x([0-9A-Fa-f]+))?")

# per-offset kind counts and value distribution
per = collections.defaultdict(lambda: [0, 0, collections.Counter()])
for ln in lines:
    m = pat.search(ln)
    if not m:
        continue
    a = int(m.group(2), 16)
    if not (0x21E0B3B000 <= a <= 0x21E0B3C100):
        continue
    idx = 0 if m.group(1) == "Read64" else 1
    per[a][idx] += 1
    if m.group(3):
        per[a][2][int(m.group(3), 16)] += 1

for a in sorted(per):
    r, w, vals = per[a]
    print("0x%016X off=+0x%02X reads=%d writes=%d distinct_vals=%d" % (a, a - 0x21E0B3BFE0, r, w, len(vals)))
    for v, c in vals.most_common(6):
        print("      -> 0x%016X x%d" % (v, c))

# interleaving: print a window of raw lines around first few band hits
print("\n=== context around first band hit ===")
idxs = [i for i, ln in enumerate(lines) if "21E0B3B" in ln][:1]
for i in idxs:
    for j in range(max(0, i - 12), min(len(lines), i + 60)):
        print("%6d %s" % (j, lines[j][:150]))