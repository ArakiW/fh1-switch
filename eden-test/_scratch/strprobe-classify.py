#!/usr/bin/env python3
"""Classify the addresses STRPROBE captured, against the Xbox 360 guest map.

The probe works -- 233 calls, 33 distinct addresses -- but the content is not text.
That refutes the "case-insensitive string hash / asset lookup" story I built from
reading the loop: a string hash would be fed pointers into name tables, not pointers
scattered across physical memory.

So the question becomes WHERE those pointers land.  The 360 map (Xenia
src/xenia/memory.h) is:
    0x00000000-0x3FFFFFFF  virtual,  4 KiB pages
    0x40000000-0x7FFFFFFF  virtual, 64 KiB pages
    0x80000000-0x8FFFFFFF  XEX,      64 KiB pages
    0x90000000-0x9FFFFFFF  XEX,       4 KiB pages
    0xA0000000-0xBFFFFFFF  physical, 64 KiB pages
    0xC0000000-0xDFFFFFFF  physical, 16 MB
    0xE0000000-0xFFFFFFFF  physical,  4 KiB pages

Physical reads before the GPU is up are the interesting case: that is where the
Xenos ring buffers and command streams live, and the guest has demonstrably never
reached graphics bring-up (graphics chain 0 hits, GFX-BAND inband=0 over 35,281
indirect dispatches).  If it is dereferencing physical memory now, that is a lead,
not a detail.

Read from the run's own census log; the classification is done here rather than
trusted from the probe's ASCII rendering.
"""
import collections
import re
from pathlib import Path

CC = Path(r"E:\AI\FH1_SWITCH\eden-test\runs\hotglobal-20261006-020534\fh1_call_census.log")
lines = CC.read_text(encoding="utf-8", errors="replace").splitlines()

# take the LAST STRPROBE report, which is the terminal state
idx = max(i for i, l in enumerate(lines) if "STRPROBE" in l)
rows = []
for l in lines[idx:]:
    m = re.match(r"\s*STR\[\d+\]\s+@([0-9A-Fa-f]{8})\s+len=(\d+)\s+x(\d+)\s+'(.*)'\s*$", l)
    if not m:
        if rows:
            break
        continue
    rows.append((int(m.group(1), 16), int(m.group(2)), int(m.group(3)), m.group(4)))
print("parsed %d STR rows from the last report" % len(rows))
if not rows:
    raise SystemExit("no rows -- the probe's line shape changed; re-read it before concluding")


def region(a):
    if a < 0x40000000:
        return "virtual 4K"
    if a < 0x80000000:
        return "virtual 64K"
    if a < 0x90000000:
        return "XEX 64K"
    if a < 0xA0000000:
        return "XEX 4K"
    if a < 0xC0000000:
        return "PHYSICAL 64K"
    if a < 0xE0000000:
        return "PHYSICAL 16MB"
    return "PHYSICAL 4K"


byregion = collections.Counter(region(a) for a, _, _, _ in rows)
print()
print("=== where the pointers land ===")
for r, n in byregion.most_common():
    print("  %-14s %3d rows  (%.1f%%)" % (r, n, 100.0 * n / len(rows)))
print()

uniq = collections.Counter(a for a, _, _, _ in rows)
print("=== the distinct addresses, most frequent first ===")
for a, n in uniq.most_common():
    print("  %08X  x%-4d %-14s" % (a, n, region(a)))
print()

phys = [a for a in uniq if region(a).startswith("PHYSICAL")]
print("=== summary ===")
print("  distinct addresses        : %d" % len(uniq))
print("  in the XEX image          : %d" % sum(1 for a in uniq if region(a).startswith("XEX")))
print("  in guest virtual memory   : %d" % sum(1 for a in uniq if region(a).startswith("virtual")))
print("  in PHYSICAL memory        : %d" % len(phys))
print("  rows that are physical    : %d of %d" % (byregion.get("PHYSICAL 64K", 0)
                                                   + byregion.get("PHYSICAL 16MB", 0)
                                                   + byregion.get("PHYSICAL 4K", 0), len(rows)))
print()
if phys:
    print("  The guest is dereferencing PHYSICAL memory while its graphics bring-up")
    print("  has never run. On a 360 that region holds the Xenos ring buffers and the")
    print("  command stream -- so this is a concrete lead, and it is a DIFFERENT one")
    print("  from the asset-lookup story, which this measurement refutes.")
    print()
    print("  Physical addresses seen, smallest first:")
    for a in sorted(phys):
        print("    %08X" % a)
