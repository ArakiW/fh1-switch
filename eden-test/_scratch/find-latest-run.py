import os, re, sys

RUNS = r"E:/AI/FH1_SWITCH/eden-test/runs"
dirs = [d for d in os.listdir(RUNS) if os.path.isdir(os.path.join(RUNS, d))]
dirs.sort(key=lambda s: os.path.getmtime(os.path.join(RUNS, s)))
latest = dirs[-1]
lp = os.path.join(RUNS, latest)
print("latest run:", latest)
for f in sorted(os.listdir(lp)):
    fp = os.path.join(lp, f)
    if os.path.isfile(fp):
        print("   %-50s %12d B" % (f, os.path.getsize(fp)))
print()

# find log files
logs = [f for f in os.listdir(lp) if f.lower().endswith((".log", ".txt"))]
for lf in logs:
    fp = os.path.join(lp, lf)
    sz = os.path.getsize(fp)
    if sz < 5_000_000:
        print("=== %s (%d B) ===" % (lf, sz))