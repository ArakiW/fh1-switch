#!/usr/bin/env python3
"""Size and locate the nine guest functions the PC ring showed with identical counts.

The 150 s run's PC ring gave 121,629 samples across 700 distinct functions, and nine
of them had counts of 2,008/2,009 -- a fixed set each called exactly once per round.
That is the shape of a per-frame job list, not a hang, so it is worth knowing how big
those functions are and whether they sit next to each other (a dispatch table) or are
scattered (an event subscriber list).

Sizes come from the dispatch blob: a flat array of u32, so scanning every 4-byte
alignment and filtering to the main image gives the set of known entry points, and a
function's extent is the gap to the next one.  CAVEAT, stated here because it has
already burned this project once: the blob has 423,595 main-image addresses over a
0x1620000-byte image, roughly one per 100 bytes, so a "size" is an UPPER BOUND and a
nearest-symbol-below attribution is unreliable.  The next-address gap is the honest
number and it is printed alongside the containing function for every address.
"""
import struct
import sys
from pathlib import Path

BLOB = Path(r"E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1\ppc_func_mappings.bin")
NM = Path(r"E:\AI\FH1_SWITCH\eden-test\_scratch\fh1-nm-sorted.txt")

NINE = [0x82A7E5A8, 0x82A7E68C, 0x82A7E6B0, 0x82A833D0, 0x82A833D8,
        0x82A84C38, 0x82A8B988, 0x82A8BC08, 0x82474D18]

data = BLOB.read_bytes()
addrs = set()
for off in range(4):
    buf = data[off:]
    n = len(buf) & ~3
    for (v,) in struct.iter_unpack("<I", buf[:n]):
        if 0x82000000 <= v <= 0x83620000:
            addrs.add(v)
a = sorted(addrs)
nxt = {x: (a[i + 1] if i + 1 < len(a) else None) for i, x in enumerate(a)}
print("dispatch blob: %d main-image addresses over 0x1620000 bytes = one per %.0f bytes"
      % (len(a), 0x1620000 / len(a)))

# host-side symbol names, when available
names = {}
if NM.exists():
    import re
    enc = "utf-16" if NM.read_bytes()[:2] in (b"\xff\xfe", b"\xfe\xff") else "utf-8"
    pat = re.compile(r"^([0-9a-fA-F]+)\s+\S\s+(.+)$")
    prev = -1
    with NM.open("r", encoding=enc, errors="replace") as fh:
        for line in fh:
            m = pat.match(line.rstrip("\n"))
            if m:
                v = int(m.group(1), 16)
                if v < prev:
                    break
                names[v] = m.group(2).strip()
                prev = v

print()
print("%-12s %-10s %-34s %s" % ("address", "size<=?", "host symbol (vaddr 0 = NRO)", "guest neighbours"))
for f in sorted(NINE):
    n = nxt.get(f)
    size = (n - f) if n else None
    sym = names.get(f, "(not in NRO symtab)")
    near = [x for x in a if f - 0x40 <= x <= f + 0x40 and x != f]
    nb = ", ".join("%08X" % x for x in near[:4])
    print("%08X   %-10s %-34s %s" % (f, ("0x%X" % size) if size else "?", sym[:34], nb))

print()
print("sorted, are they clustered?")
s = sorted(NINE)
gaps = [s[i + 1] - s[i] for i in range(len(s) - 1)]
print("  addresses: %s" % ", ".join("%08X" % x for x in s))
print("  gaps      : %s" % ", ".join("0x%X" % g for g in gaps))
if max(gaps) < 0x4000:
    print("  => CLUSTERED: they look like a table/dispatch list")
else:
    print("  => SCATTERED: more like an event-subscriber list than a table")
