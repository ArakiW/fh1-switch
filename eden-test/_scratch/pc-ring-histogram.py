#!/usr/bin/env python3
"""What is the guest spending its 549,879 function entries on?

The PC-SAMPLE ring holds the most recent N guest function ENTRIES (pc_sample is called
from the DEFINE_REX_FUNC forwarder, so it counts calls, not time).  With the run no
longer wedged, the ring is 1024 real calls instead of 803 total calls for the whole
session, so it is finally a usable picture of what the guest is doing at the end.

Two readings matter and they point opposite ways:
  * one function dominating        -> the guest is spinning in a new loop
  * a broad spread of real names  -> the guest is executing game code
Print both: the top entries AND how much of the ring the top three cover, because
"top 1 is 90%" and "top 1 is 3%" are the whole question.
"""
import re
import sys
from collections import Counter

LOG = sys.argv[1]
LINE = re.compile(r"^\s+i=(\d+)\s+fn=(\S+)\s+base=(\S+)")

rows = []
in_ring = False
dumps = []                      # one list per PC-SAMPLE dump
with open(LOG, "r", encoding="utf-8", errors="replace") as fh:
    for line in fh:
        if "PC-SAMPLE entries=" in line:
            in_ring = True
            continue
        if in_ring:
            m = LINE.match(line.rstrip("\n"))
            if m:
                rows.append((int(m.group(1)), m.group(2)))
            elif line.strip() and not line.startswith(" "):
                if rows:
                    dumps.append(rows)
                    rows = []
                in_ring = False
if rows:
    dumps.append(rows)

if not dumps:
    print("no PC-SAMPLE ring entries parsed from %s" % LOG)
    sys.exit(1)

# WHICH DUMP MATTERS.  The census log dumps the ring once per heartbeat, so pooling
# every dump measures the whole run.  In the 150 s run every logged event was in the
# first 29 s, so the pooled histogram is the BOOT SEQUENCE, not steady state.  The
# last dump is the most recent 1024 calls, i.e. what the guest is doing at the end.
# An earlier revision reported "700 distinct functions, top 1 = 4.8%, therefore
# running" from the pooled set and was measuring startup.
d = dumps[-1]
rows = d
print("PC-SAMPLE dumps in this log : %d" % len(dumps))
print("using the LAST dump only    : %d entries (the most recent calls)" % len(rows))
if len(dumps) > 1:
    print("(pooling all %d dumps would describe the whole run, not the current state)" % len(dumps))

# positive control: the ring must be full and the indices must be consecutive
idx = [r[0] for r in rows]
print("ring entries parsed : %d" % len(rows))
print("index range         : %d .. %d" % (idx[0], idx[-1]))
consec = all(idx[i + 1] == idx[i] + 1 for i in range(len(idx) - 1))
print("indices consecutive : %s  (a False here means the dump skipped or wrapped)" % consec)
print()

counts = Counter(fn for _, fn in rows)
tot = len(rows)
print("distinct guest functions: %d" % len(counts))
print()
print("=== top 30 by call count ===")
for fn, n in counts.most_common(30):
    bar = "#" * max(1, int(round(60.0 * n / tot)))
    print("  %5d  %5.1f%%  %-28s %s" % (n, 100.0 * n / tot, fn[:28], bar))

top = [n for _, n in counts.most_common(3)]
print()
print("concentration:")
print("  top 1 function  covers %5.1f%% of the ring" % (100.0 * top[0] / tot))
print("  top 3 functions cover %5.1f%% of the ring" % (100.0 * sum(top) / tot))
if top[0] / tot > 0.5:
    print("  => SPINNING: one function owns most of the calls")
elif top[0] / tot > 0.15:
    print("  => a few hot functions dominate; probably a real inner loop, not a hang")
else:
    print("  => SPREAD: no single function owns the ring, which is what running game")
    print("     code looks like.  The guest is executing, not wedged.")
