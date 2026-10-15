#!/usr/bin/env python3
"""Is the guest progressing, or looping on XObject reuse forever?

The 150 s run's trace log ended with nothing but

    XOBJ PRE  host=0x83442dd0 ... blink=0xf800039c branch=enter resolved=0
    XOBJ POST host=0x83442dd0 ... branch=reuse resolved=1

repeated, which is the shape of a livelock as much as it is the shape of a frame loop.
The two are told apart by whether the mix of events changes over the run: a game that
is booting up reaches new phases (XEX loads, XUM calls, MARK lines) and its event
population changes; a livelock emits the same few events forever.

So: bucket the trace log by the "alive Ns" markers it interleaves, and report per-bucket
which event kinds appear and how many distinct hosts are touched.  Rising distinct
counts = progress.  Flat = a loop.
"""
import re
import sys
from collections import Counter, defaultdict

LOG = sys.argv[1]
ALIVE = re.compile(r"^alive (\d+) s")
KINDS = [("XOBJ", "XOBJ "), ("XUM", "XUM "), ("MMAN", "MMAN "), ("AR ", "AR grant"),
         ("MARK", "MARK "), ("BOOTGATE", "BOOTGATE"), ("OTHER-ERROR", "[ERR"),
         ("FATAL", "[FATAL]"), ("FACADE", "facade ")]

buckets = defaultdict(lambda: {"lines": 0, "hosts": set(), "kinds": Counter()})
cur = -1
total = Counter()
with open(LOG, "r", encoding="utf-8", errors="replace") as fh:
    for line in fh:
        line = line.rstrip("\n")
        m = ALIVE.match(line)
        if m:
            cur = int(m.group(1)) // 30 * 30
            b = buckets[cur]
            b["lines"] += 1
            b["kinds"]["ALIVE"] += 1
            continue
        if cur < 0:
            continue
        b = buckets[cur]
        b["lines"] += 1
        matched = False
        for name, pat in KINDS:
            if pat in line:
                b["kinds"][name] += 1
                total[name] += 1
                matched = True
                break
        if not matched:
            b["kinds"]["other"] += 1
            total["other"] += 1
        h = re.search(r"host=(0x[0-9A-Fa-f]+)", line)
        if h:
            b["hosts"].add(h.group(1))

print("log: %s" % LOG)
print("30 s buckets present: %s" % ", ".join(str(k) for k in sorted(buckets)))
print()
print("%-8s %-8s %-9s  %s" % ("t(s)", "lines", "hosts", "event mix"))
for k in sorted(buckets):
    b = buckets[k]
    mix = " ".join("%s=%d" % (n, c) for n, c in b["kinds"].most_common(6))
    print("%-8s %-8d %-9d  %s" % ("%d-%d" % (k, k + 29), b["lines"], len(b["hosts"]), mix))
print()
print("whole run: %s" % ", ".join("%s=%d" % (n, c) for n, c in total.most_common()))
first, last = min(buckets), max(buckets)
bf, bl = buckets[first], buckets[last]
print()
print("first bucket %d-%d: %d distinct hosts, kinds %s"
      % (first, first + 29, len(bf["hosts"]), dict(bf["kinds"])))
print("last  bucket %d-%d: %d distinct hosts, kinds %s"
      % (last, last + 29, len(bl["hosts"]), dict(bl["kinds"])))
if len(bl["hosts"]) > len(bf["hosts"]) * 1.2:
    print("=> host population GREW: the guest is reaching new objects, i.e. progressing")
elif len(bl["hosts"]) == 0:
    print("=> no XOBJ traffic in the last bucket at all: whatever it was doing has stopped")
else:
    print("=> host population FLAT: same objects being reused, the shape of a loop")
