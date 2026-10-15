import os

RUNS = r"E:/AI/FH1_SWITCH/eden-test/runs"
needle = b"FN-WATCH"
hits = []
dirs = [d for d in os.listdir(RUNS) if os.path.isdir(os.path.join(RUNS, d))]
dirs.sort()
for d in dirs:
    dp = os.path.join(RUNS, d)
    found = []
    for f in sorted(os.listdir(dp)):
        fp = os.path.join(dp, f)
        if not os.path.isfile(fp):
            continue
        try:
            with open(fp, "rb") as fh:
                data = fh.read()
        except Exception:
            continue
        if needle in data:
            found.append((f, data.count(needle)))
    if found:
        hits.append((d, found))
        print("%-32s %s" % (d, found))

print("\nruns scanned:", len(dirs), " with FN-WATCH:", len(hits))
if hits:
    print("\nNEWEST with FN-WATCH:", hits[-1][0])