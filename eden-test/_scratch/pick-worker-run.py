import os, re, glob, sys

RUNS = r"E:/AI/FH1_SWITCH/eden-test/runs"
rows = []
rowpat = re.compile(r"^\s{2}(sub_[0-9A-Fa-f]+)\s+entries=(\d+)")
thrpat = re.compile(r"F-handle=(\w+).*?tid=(\w+) start=(\S+)")

for d in sorted(glob.glob(os.path.join(RUNS, "fnw5[789]-*"))):
    tag = os.path.basename(d)
    cen = os.path.join(d, "fh1_call_census.log")
    cra = os.path.join(d, "fh1_crash.log")
    if not os.path.exists(cen):
        continue
    lines = open(cen, "r", encoding="latin-1", errors="replace").read().split("\n")
    hdr = [k for k, L in enumerate(lines) if L.startswith("FN-WATCH cumulative")]
    got = {}
    tot = None
    if hdr:
        for L in lines[hdr[-1] + 1:hdr[-1] + 200]:
            m = rowpat.match(L)
            if m:
                got.setdefault(m.group(1), int(m.group(2)))
            if L.strip().startswith("fn_watch_total"):
                tot = L.strip().split("=")[1].split()[0]
                break
    worker = got.get("sub_8255AE10")
    total = tot or "-"
    # the worker row exists in fnw57+ builds only
    rows.append((tag, total, worker, got.get("sub_824843E8"), got.get("sub_82C00E50")))

print("%-26s %-9s %-8s %-10s %s" % ("run", "fn_total", "8255AE10", "824843E8", "82C00E50"))
for t, tot, w, e, r in rows:
    mark = "  <== worker ran" if (w or 0) > 0 else "  (degenerate: worker never entered)"
    print("%-26s %-9s %-8s %-10s %-9s%s" % (t, tot, w, e, r, mark))

print()
print("=== threads by start_address in the runs where the worker RAN ===")
for t, tot, w, e, r in rows:
    if not (w or 0) > 0:
        continue
    cra = os.path.join(RUNS, t, "fh1_crash.log")
    if not os.path.exists(cra):
        continue
    tl = open(cra, "r", encoding="latin-1", errors="replace").read().split("\n")
    idx = [i for i, L in enumerate(tl) if L.startswith("THREADS")]
    if not idx:
        continue
    print("  %s  (last THREADS block at line %d)" % (t, idx[-1] + 1))
    for L in tl[idx[-1] + 1:idx[-1] + 40]:
        m = thrpat.search(L)
        if m:
            mark = "   <== sub_8255AE10" if m.group(3).upper() == "8255AE10" else ""
            print("      %s  tid=%s  start=%s%s" % (m.group(1), m.group(2), m.group(3), mark))
