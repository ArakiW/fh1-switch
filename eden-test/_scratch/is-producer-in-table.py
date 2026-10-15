#!/usr/bin/env python3
"""Is the job-queue producer reachable at all?

Established so far, with working positive controls on the search forms:
  * the recompiled guest DOES carry PPC names: DEFINE_REX_FUNC(sub_82A74820)
  * sub_82A74820 has ZERO direct call sites (0) while sub_82A7F140 has 1,429
  * so it is only reachable through REX_CALL_INDIRECT_FUNC, i.e. the function
    table built from ppc_func_mappings.bin
  * and the PC ring shows 0 samples of it, so the indirect path never lands there

That leaves one possibility that is a data question, not a code question: the address
may not be in the table at all, in which case no indirect call can ever resolve to it
and the enqueuer is unreachable in this build regardless of what the guest does.

The blob is a flat array of little-endian u32, so the record layout does not have to
be known: collect every u32 in the main-image range from all four alignments.  The
positive control is the main image's declared entry, 0x82A6FBC0, seen in every run
log -- if that is missing the extraction is broken and everything below is void.
"""
import struct
import sys
from pathlib import Path

BLOB = Path(r"E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1\ppc_func_mappings.bin")
IMAGE_LO, IMAGE_HI = 0x82000000, 0x83620000

WANT = [
    ("sub_82A74820  job-queue producer", 0x82A74820),
    ("sub_82A7F140  steady-state #1",     0x82A7F140),
    ("sub_82A7C8E0  blocked frame",       0x82A7C8E0),
    ("sub_82A7D44C  blocked frame",       0x82A7D44C),
    ("sub_82A6FBC0  image entry (ctl)",   0x82A6FBC0),
    ("sub_82465EF8  the wait primitive",  0x82465EF8),
]

data = BLOB.read_bytes()
seen = set()
for off in range(4):
    buf = data[off:]
    n = len(buf) & ~3
    for (v,) in struct.iter_unpack("<I", buf[:n]):
        if IMAGE_LO <= v <= IMAGE_HI:
            seen.add(v)

a = sorted(seen)
print("blob %d B, %d distinct main-image addresses" % (len(data), len(a)))
ctl_ok = 0x82A6FBC0 in seen
print("positive control 0x82A6FBC0 present: %s" % ctl_ok)
if not ctl_ok:
    print("  control MISSING -- extraction broken, everything below is meaningless")
    sys.exit(1)
print()
for label, v in WANT:
    hit = v in seen
    if hit:
        i = a.index(v)
        nb = a[i + 1] if i + 1 < len(a) else None
        size = (nb - v) if nb else None
        print("  %-36s %08X  IN TABLE   next %s size<=%s"
              % (label, v, ("%08X" % nb) if nb else "-", ("0x%X" % size) if size else "?"))
    else:
        # is it inside some other function's extent?  that would mean the address
        # exists in the image but was never registered as its own entry
        i = __import__("bisect").bisect_right(a, v) - 1
        if i >= 0 and (i + 1 >= len(a) or v < a[i + 1]):
            print("  %-36s %08X  NOT AN ENTRY (falls inside %08X's extent, size<=%s)"
                  % (label, v, a[i], ("0x%X" % (a[i + 1] - a[i])) if i + 1 < len(a) else "?"))
        else:
            print("  %-36s %08X  *** NOT IN THE TABLE AT ALL ***" % (label, v))
