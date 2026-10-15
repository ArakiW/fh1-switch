#!/usr/bin/env python3
"""Classify the STR-probe addresses against every guest address range we know about.

The claim under test: the previous lanes only checked the addresses against the
MMAN *place* (backed) ranges and concluded "never allocated". They never checked
the 9 MMAN *view* ranges, and never checked the sub-4GiB band at all.

All arithmetic in Python: bare hex > Int32 overflows in PowerShell.
"""
import re
import sys
import collections

CENSUS = sys.argv[1] if len(sys.argv) > 1 else \
    r"E:\AI\FH1_SWITCH\eden-test\runs\hotglobal-20261006-112653\fh1_call_census.log"
TRACE = sys.argv[2] if len(sys.argv) > 2 else \
    r"E:\AI\FH1_SWITCH\eden-test\runs\hotglobal-20261006-112653\fh1_trace.log"

# --- guest range facts, all from this run's own logs -------------------------
XEX_LO, XEX_HI = 0x82000000, 0x83620000        # XEX image, per project notes
ARENA_FLOOR = 0x100000000                        # every view[] and place[] starts here

str_re = re.compile(r"STR\[(\d+)\]\s+([0-9A-Fa-f]{1,16}):.*?region=([0-9A-Fa-f]+)\+([0-9A-Fa-f]+)")
addrs, regions = [], {}
with open(CENSUS, "r", encoding="utf-8", errors="replace") as f:
    for line in f:
        m = str_re.search(line)
        if m:
            a = int(m.group(2), 16)
            addrs.append(a)
            regions[a] = (int(m.group(3), 16), int(m.group(4), 16))

# MMAN view[] = recorded, NOT backed
view_re = re.compile(r"MMAN view\[(\d+)\] addr=(0x[0-9a-fA-F]+) want=(0x[0-9a-fA-F]+)")
views = []
with open(TRACE, "r", encoding="utf-8", errors="replace") as f:
    for line in f:
        m = view_re.search(line)
        if m:
            lo = int(m.group(2), 16)
            views.append((int(m.group(1)), lo, lo + int(m.group(3), 16)))

# MMAN place = actually backed
place_re = re.compile(r"MMAN place addr=(0x[0-9a-fA-F]+) want=(0x[0-9a-fA-F]+) got=(0x[0-9a-fA-F]+)")
places = []
with open(TRACE, "r", encoding="utf-8", errors="replace") as f:
    for line in f:
        m = place_re.search(line)
        if m:
            lo = int(m.group(1), 16)
            places.append((lo, lo + int(m.group(3), 16)))


def inside(a, lo, hi):
    return lo <= a < hi


def first_hit(a, ranges):
    for entry in ranges:
        if len(entry) == 3:
            idx, lo, hi = entry
        else:
            idx, (lo, hi) = None, entry
        if inside(a, lo, hi):
            return (idx, lo, hi) if idx is not None else (lo, hi)
    return None


print("=" * 74)
print("INPUTS")
print("=" * 74)
print("STR rows parsed          : %d" % len(addrs))
print("distinct addresses       : %d" % len(set(addrs)))
print("view[] ranges (recorded) : %d" % len(views))
print("place ranges (backed)    : %d" % len(places))
print()

print("=" * 74)
print("WHERE THE 9 VIEWS ACTUALLY SIT")
print("=" * 74)
for idx, lo, hi in sorted(views):
    print("  view[%d]  0x%012X .. 0x%012X   (%.2f GiB)" % (idx, lo, hi, (hi - lo) / 2**30))
print()

print("=" * 74)
print("WHERE THE PROBED ADDRESSES SIT")
print("=" * 74)
uniq = sorted(set(addrs))
print("  min 0x%08X   max 0x%08X" % (uniq[0], uniq[-1]))
below = sum(1 for a in uniq if a < ARENA_FLOOR)
print("  < 0x100000000 (below arena floor) : %d / %d" % (below, len(uniq)))
in_xex = sum(1 for a in uniq if inside(a, XEX_LO, XEX_HI))
print("  inside XEX image 0x82000000..0x83620000 : %d / %d" % (in_xex, len(uniq)))
above_xex = sum(1 for a in uniq if a >= XEX_HI and a < ARENA_FLOOR)
print("  ABOVE XEX image but still < 4 GiB     : %d / %d" % (above_xex, len(uniq)))
print()

print("=" * 74)
print("THE TEST THE EARLIER LANES NEVER RAN")
print("=" * 74)
in_view = [a for a in uniq if first_hit(a, views)]
in_place = [a for a in uniq if first_hit(a, places)]
print("  inside a view[] range  (recorded, NOT backed) : %d / %d" % (len(in_view), len(uniq)))
print("  inside a place[] range (backed)               : %d / %d" % (len(in_place), len(uniq)))
if in_view:
    for a in in_view[:10]:
        idx, lo, hi = first_hit(a, views)
        print("     0x%08X -> view[%d] +0x%X" % (a, idx, a - lo))
print()

print("=" * 74)
print("HISTOGRAM BY 256 MiB BAND")
print("=" * 74)
band = collections.Counter(a >> 28 for a in uniq)
for k in sorted(band):
    lo = k << 28
    tag = ""
    if inside(lo, XEX_LO, XEX_HI):
        tag = "  <- XEX image band"
    if lo >= ARENA_FLOOR:
        tag += "  <- arena band"
    print("  0x%08X..0x%08X  %4d  (%.1f%%)%s" % (lo, lo + 0x0FFFFFFF, band[k],
                                                 100.0 * band[k] / len(uniq), tag))
print()

print("=" * 74)
print("REGIONS THE PROBE ITSELF REPORTED")
print("=" * 74)
reg = collections.Counter()
for a, (rbase, rsize) in regions.items():
    reg[(rbase, rsize)] += 1
for (rbase, rsize), n in reg.most_common(12):
    tag = "  <- XEX image" if inside(rbase, XEX_LO, XEX_HI) else ""
    print("  base 0x%08X size 0x%09X (%.1f MiB)  rows=%d%s" % (rbase, rsize, rsize / 2**20, n, tag))
