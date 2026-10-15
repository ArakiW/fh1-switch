import os, re, sys

RUNS = r"E:/AI/FH1_SWITCH/eden-test/runs"
dirs = [d for d in os.listdir(RUNS) if os.path.isdir(os.path.join(RUNS, d))]
dirs.sort(key=lambda s: os.path.getmtime(os.path.join(RUNS, s)))
RUN = os.path.join(RUNS, dirs[-1])
print("run:", RUN)
for f in sorted(os.listdir(RUN)):
    fp = os.path.join(RUN, f)
    if os.path.isfile(fp):
        print("   %-34s %10d B" % (f, os.path.getsize(fp)))

p = os.path.join(RUN, "fh1_hostptr_scan.log")
lines = open(p, "r", encoding="utf-8", errors="replace").read().split("\n")

blocks = [i for i, L in enumerate(lines) if "CODE-EXACT (monotonic" in L]
print("\nCODE-EXACT blocks: %d" % len(blocks))
if not blocks:
    sys.exit("*** NO CODE-EXACT BLOCKS -- the instrument did not run ***")

last = blocks[-1]
print("\n=== LAST CODE-EXACT BLOCK (cumulative, never evicted) ===")
for L in lines[last:last + 9]:
    if "CODE-EXACT" in L:
        print("  " + L.strip())

cov = [L for L in lines if "COVER listed" in L]
if cov:
    print("\n=== coverage ===")
    print("  " + cov[-1].strip())

rng = [L for L in lines if L.strip().startswith("RANGE 2")]
if rng:
    print("\n=== RANGE 2 (v80000000.image) last 3 sweeps ===")
    for L in rng[-3:]:
        print("  " + L.strip())

print("\n=== trend of the exact counters across the run ===")
for bi in list(range(0, len(blocks), max(1, len(blocks) // 8))) + [len(blocks) - 1]:
    s = blocks[bi]
    vals = {}
    for L in lines[s:s + 9]:
        m = re.search(r'CODE-EXACT ([0-9A-F]{8}) hits=(\d+)', L)
        if m:
            vals[int(m.group(1), 16)] = int(m.group(2))
    print("  blk %3d  " % bi + "  ".join("%08X=%d" % (a, vals.get(a, -1))
                                          for a in (0x82A74820, 0x82A746F8, 0x82A7A280,
                                                    0x82A73840, 0x82A75328, 0x82A7E930)))