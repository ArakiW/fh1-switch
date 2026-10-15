#!/usr/bin/env python3
"""Re-measure STRPROBE with the CORRECTED field split.

Before the fix, StrSlot::addr held `*p` -- the first four bytes OF the string -- and
every page query was asked about that number.  The log now prints two labelled
fields:

    ptr=XXXXXXXX   the guest VA the guest actually passed in r3   <-- the address
    d0=XXXXXXXX    the first four bytes of the string at ptr        <-- content

This script answers the question the old data could not answer: are the string
POINTERS mapped, committed, readable, and inside a heap?

Usage:  python str-ptr-verify.py <fh1_call_census.log> [fh1_trace.log]
"""
import re
import sys
import collections

CENSUS = sys.argv[1] if len(sys.argv) > 1 else \
    r"E:\AI\FH1_SWITCH\eden-test\runs\PLACEHOLDER\fh1_call_census.log"
TRACE = sys.argv[2] if len(sys.argv) > 2 else \
    r"E:\AI\FH1_SWITCH\eden-test\runs\PLACEHOLDER\fh1_trace.log"

XEX_LO, XEX_HI = 0x82000000, 0x83620000
ARENA_FLOOR = 0x100000000

# ptr=..., d0=..., then the 8 call-time bytes, then len=/x/site=, then the flags.
row = re.compile(
    r"STR\[(\d+)\]\s+ptr=([0-9A-Fa-f]+)\s+d0=([0-9A-Fa-f]+)\s+"
    r"((?:[0-9A-Fa-f]{2}\s+){0,8})"
    r"len=(\d+)\s+x(\d+)\s+site=([0-9A-Fa-f]+)\s+"
    r"(IN-HEAP|NOT-IN-HEAP)\s+(committed|UNCOMMITTED)\s+"
    r"(readable|NOT-READABLE)"
)

rows = []
with open(CENSUS, "r", encoding="utf-8", errors="replace") as f:
    for line in f:
        m = row.search(line)
        if m:
            rows.append({
                "ptr": int(m.group(2), 16),
                "d0": int(m.group(3), 16),
                "len": int(m.group(5)),
                "site": m.group(7),
                "heap": m.group(8) == "IN-HEAP",
                "committed": m.group(9) == "committed",
                "readable": m.group(10) == "readable",
            })

views, places = [], []
vre = re.compile(r"MMAN view\[\d+\] addr=(0x[0-9a-fA-F]+) want=(0x[0-9a-fA-F]+)")
pre = re.compile(r"MMAN place addr=(0x[0-9a-fA-F]+) want=(0x[0-9a-fA-F]+) got=(0x[0-9a-fA-F]+)")
try:
    with open(TRACE, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            m = vre.search(line)
            if m:
                lo = int(m.group(1), 16)
                views.append((lo, lo + int(m.group(2), 16)))
            m = pre.search(line)
            if m:
                lo = int(m.group(1), 16)
                places.append((lo, lo + int(m.group(3), 16)))
except FileNotFoundError:
    print("note: trace log not found; view/place cross-check skipped")

print("=" * 72)
print("PARSED %d STR rows, %d distinct ptr, %d distinct d0"
      % (len(rows), len({r["ptr"] for r in rows}), len({r["d0"] for r in rows})))
if not rows:
    print("NO ROWS PARSED -- check the log format before drawing any conclusion.")
    sys.exit(1)
print("=" * 72)

ptrs = sorted({r["ptr"] for r in rows})
print("ptr range : 0x%08X .. 0x%08X" % (ptrs[0], ptrs[-1]))
print("  < 4 GiB (arena floor)      : %d / %d" % (sum(1 for p in ptrs if p < ARENA_FLOOR), len(ptrs)))
print("  inside XEX image           : %d / %d"
      % (sum(1 for p in ptrs if XEX_LO <= p < XEX_HI), len(ptrs)))
print("  inside a view[] range      : %d / %d"
      % (sum(1 for p in ptrs if any(lo <= p < hi for lo, hi in views)), len(ptrs)))
print("  inside a place[] range     : %d / %d"
      % (sum(1 for p in ptrs if any(lo <= p < hi for lo, hi in places)), len(ptrs)))
print()

print("=" * 72)
print("THE ACTUAL QUESTION: page state OF THE POINTER")
print("=" * 72)
n = len(rows)
print("  IN-HEAP        : %5d / %d  (%.1f%%)" % (sum(r["heap"] for r in rows), n, 100.0 * sum(r["heap"] for r in rows) / n))
print("  committed      : %5d / %d  (%.1f%%)" % (sum(r["committed"] for r in rows), n, 100.0 * sum(r["committed"] for r in rows) / n))
print("  readable       : %5d / %d  (%.1f%%)" % (sum(r["readable"] for r in rows), n, 100.0 * sum(r["readable"] for r in rows) / n))
print("  committed+readable (what actually matters):")
ok = sum(1 for r in rows if r["committed"] and r["readable"])
print("                   %5d / %d  (%.1f%%)" % (ok, n, 100.0 * ok / n))
print()

print("=" * 72)
print("CALL SITES")
print("=" * 72)
for site, c in collections.Counter(r["site"] for r in rows).most_common(10):
    print("  site %s  rows=%d" % (site, c))
print()

print("=" * 72)
print("PTR HISTOGRAM BY 256 MiB BAND")
print("=" * 72)
band = collections.Counter(p >> 28 for p in ptrs)
for k in sorted(band):
    lo = k << 28
    tag = []
    if XEX_LO <= lo < XEX_HI:
        tag.append("XEX image band")
    if lo >= ARENA_FLOOR:
        tag.append("arena band")
    print("  0x%08X..0x%08X  %4d  (%.1f%%)  %s"
          % (lo, lo + 0x0FFFFFFF, band[k], 100.0 * band[k] / len(ptrs), " ".join(tag)))
print()

print("=" * 72)
print("SANITY: does d0 (string content) still look 'scattered'?")
print("  If yes, that is what the OLD run measured -- and it was content, not addresses.")
print("=" * 72)
d0s = sorted({r["d0"] for r in rows})
print("  d0 range 0x%08X..0x%08X   distinct=%d" % (d0s[0], d0s[-1], len(d0s)))
print("  d0 < 4 GiB: %d / %d" % (sum(1 for d in d0s if d < ARENA_FLOOR), len(d0s)))
