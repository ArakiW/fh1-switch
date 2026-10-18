import os, re, sys

RUNS = r"E:/AI/FH1_SWITCH/eden-test/runs"
tag = sys.argv[1] if len(sys.argv) > 1 else "fnw57-03-20261018-105229"
p = os.path.join(RUNS, tag, "fh1_crash.log")

if not os.path.exists(p):
    sys.exit("missing " + p)

lines = open(p, "r", encoding="latin-1", errors="replace").read().split("\n")

# a THREADS block is: header line, an optional note line, then rows until a blank/
# non-row line.  Each row carries the thread handle, so we can follow ONE handle
# across every block and see WHEN its lr changed -- which is the only way to tell
# "parked from the start" from "ran for a while and then parked".
blocks, cur = [], None
for n, L in enumerate(lines, 1):
    if L.startswith("THREADS"):
        cur = {"line": n, "rows": []}
        blocks.append(cur)
        continue
    if cur is None:
        continue
    if "F-handle=" not in L:
        if L.strip() == "":
            cur = None
        continue
    m = re.search(r"F-handle=(\w+).*?run lr=(\w+).*?r31=(\w+)", L)
    if m:
        cur["rows"].append((m.group(1), m.group(2), m.group(3)))

print("run %s   THREADS blocks = %d" % (tag, len(blocks)))
if not blocks:
    sys.exit(0)

handles = []
for h, _, _ in blocks[-1]["rows"]:
    if h not in handles:
        handles.append(h)

print()
print("per-thread lr history (first block where it appears -> last):")
for h in handles:
    hist = []
    for b in blocks:
        row = next((r for r in b["rows"] if r[0] == h), None)
        sig = ("%s/%s" % (row[1], row[2])) if row else "-"
        if not hist or hist[-1][1] != sig:
            hist.append((b["line"], sig))
    print("  thread %s  (%d distinct states)" % (h, len(hist)))
    for ln, sig in hist:
        print("      log line %-8d lr/r31 = %s" % (ln, sig))

print()
print("thread count per block (first 6 and last 6 blocks):")
for b in blocks[:6] + blocks[-6:]:
    print("  line %-8d threads=%d" % (b["line"], len(b["rows"])))

# Is any thread's lr inside sub_824843E8's range (0x824843E8..0x824866E0)?
lo, hi = 0x824843E8, 0x82486700
hits = []
for b in blocks:
    for h, lr, r31 in b["rows"]:
        try:
            v = int(lr, 16)
        except ValueError:
            continue
        if lo <= v < hi:
            hits.append((b["line"], h, lr))
print()
print("threads whose lr lies inside sub_824843E8 [0x%08X..0x%08X): %d" % (lo, hi, len(hits)))
for x in hits[:10]:
    print("   ", x)
if not hits:
    print("    NONE in any block -> the thread running sub_8255AE10 is NOT in this list,")
    print("    so the pc where it parks cannot be read with this instrument.")
