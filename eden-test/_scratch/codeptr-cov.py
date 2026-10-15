import os, re, collections

RUN = r"E:/AI/FH1_SWITCH/eden-test/runs/fnw48-20261007-210956"
p = os.path.join(RUN, "fh1_hostptr_scan.log")
lines = open(p, "r", encoding="utf-8", errors="replace").read().split("\n")

hits = []
totals = []
for L in lines:
    m = re.match(r'\s*CODE-PTR total=(\d+) ring=(\d+) showing=(\d+)', L)
    if m:
        totals.append(tuple(int(x) for x in m.groups()))
        continue
    m = re.search(r'CODE-PTR seq=(\d+) target=([0-9A-F]+) found_at=([0-9A-F]+)', L)
    if m:
        hits.append((int(m.group(2), 16), int(m.group(3), 16)))

print("CODE-PTR report headers: %d" % len(totals))
if totals:
    print("  first: total=%d ring=%d showing=%d" % totals[0])
    print("  last : total=%d ring=%d showing=%d" % totals[-1])
print("entries printed (with repeats): %d" % len(hits))

pairs = collections.Counter(hits)
print("DISTINCT (target, found_at) pairs: %d" % len(pairs))
print()
print("=== per-1MiB coverage of found_at: which regions were actually scanned ===")
cov = collections.Counter(a >> 20 for _, a in pairs)
for k in sorted(cov):
    print("   found_at in 0x%02X%06X : %4d distinct" % (k, 0, cov[k]))
print()
print("=== did the scan ever look in the code region 0x823E0000-0x831EF59C ? ===")
inc = [(t, a) for t, a in pairs if 0x823E0000 <= a <= 0x831EF59C]
print("   distinct entries found_inside code region: %d" % len(inc))
for t, a in sorted(inc)[:12]:
    print("      target=%08X at %08X" % (t, a))
print()
print("=== distinct targets (sorted), count ===")
tg = collections.Counter(t for t, _ in pairs)
print("   %d distinct target addresses" % len(tg))
print()
print("=== CONCLUSION INPUT: eviction risk ===")
if len(totals) >= 2:
    per = [totals[i+1][0]-totals[i][0] for i in range(len(totals)-1)]
    print("   ring size = %d" % totals[-1][1])
    print("   hits added between reports: min=%d max=%d avg=%.1f"
          % (min(per), max(per), sum(per)/len(per)))
    over = sum(1 for x in per if x > totals[-1][1])
    print("   reports where new hits EXCEED ring size (=> eviction, prints incomplete): %d / %d"
          % (over, len(per)))