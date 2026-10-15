#!/usr/bin/env python3
"""Size the two functions that own 52% of the guest's PC samples, straight out of
the dispatch blob.  No build, no run, no symbols beyond what the blob already has.

Why these two: the PC-SAMPLE ring (803 samples, 60 s) came out as
    212  26.2%  sub_824683B0
    210  26.0%  sub_82CBB4D0
i.e. two functions own more than half of all samples.  The earlier crash log had
0x82CBB4EC in a thread's saved stack, and handover section 0A.0c already named
sub_82CBB520 as a "period-3 loop" -- which is 0x50 bytes from sub_82CBB4D0.  If
0x82CBB4EC falls inside sub_82CBB4D0's extent, that ties the crash stack to the
hot function instead of leaving it a coincidence.

The blob is a flat array of little-endian u32 pairs scanned over all 4 byte
offsets, so it does not need its record layout known.  Entries are then filtered
to the main image range and sorted; a function's size is the gap to the next
higher entry, which is exact when the blob is dense and an upper bound when not.
"""
import struct
import sys
from collections import defaultdict

BLOB = r"E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1\ppc_func_mappings.bin"
TARGETS = [0x824683B0, 0x82CBB4D0, 0x82CBB520, 0x82CBB4EC, 0x824090B0, 0x82CC6250]
PROBE = 0x82CBB4EC  # the return address that showed up in the crash stack

data = open(BLOB, "rb").read()
print("blob: %s  %d B" % (BLOB.rsplit("\\", 1)[-1], len(data)))

# union over all 4 alignments: collect u32 values that look like main-image addrs
seen = set()
for off in range(4):
    buf = data[off:]
    n = len(buf) & ~3
    for (v,) in struct.iter_unpack("<I", buf[:n]):
        if 0x82000000 <= v <= 0x83620000:
            seen.add(v)

# positive control: a value the loader is known to have printed
ctl = 0x82A6FBC0  # XUM entry_point, seen in every run log
print("positive control 0x82A6FBC0 present in blob: %s" % (ctl in seen))
if ctl not in seen:
    print("  control MISSING -- the extraction is broken, sizes below are meaningless")
    sys.exit(1)

addrs = sorted(seen)
print("distinct main-image addresses in blob: %d" % len(addrs))
nxt = {}
for i, a in enumerate(addrs):
    nxt[a] = addrs[i + 1] if i + 1 < len(addrs) else None

print("")
print("%-12s %-10s %-10s  %s" % ("addr", "size", "next", "verdict"))
for t in TARGETS:
    if t not in seen:
        print("%08X   ABSENT from blob" % t)
        continue
    n = nxt[t]
    size = (n - t) if n is not None else None
    print("%08X   %-10s %-10s" % (t, ("0x%X" % size) if size is not None else "?",
                                  ("%08X" % n) if n is not None else "-"), end="  ")
    # is the probe return address inside this function?
    if t <= PROBE < (n if n is not None else t + 0x1000):
        print("<= contains 0x%08X" % PROBE)
    else:
        print("")

# for the two hot functions, list their neighbours so the call neighbourhood is visible
print("")
for t in (0x824683B0, 0x82CBB4D0):
    if t not in seen:
        continue
    print("neighbourhood of %08X:" % t)
    lo = [a for a in addrs if t - 0x200 <= a <= t + 0x200]
    for a in lo:
        n = nxt[a]
        print("   %08X  size=%s" % (a, ("0x%X" % (n - a)) if n else "?"))
    print("")
