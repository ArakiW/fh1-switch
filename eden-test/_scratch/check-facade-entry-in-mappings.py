#!/usr/bin/env python3
"""Is guest address 0x88050800 actually present in the xmedia function-mappings file?

The run dies at `Execute(88050800): function not in function table`, while the
loader simultaneously reports
    ppc_func_mappings_xmedia.bin has 19186 entries outside its own code range
    facade xmedia: 19186 mappings loaded, image 88000000-882B0000,
                                     code 88050000-8824873C
Both numbers are 19186, i.e. EVERY entry is flagged as outside the code range.
Two possibilities, and they need opposite fixes:

  (a) the file never contains 0x88050800  -> the mapping data is wrong
  (b) the file contains it but the loader drops/rejects it -> the validator is wrong

This decides between them without a build and without a run, so it is the first
thing to check.  Positive control first: 0x88050388 (the address in the FATAL
line) and the code-range endpoints are searched too, and the total distinct
32-bit values that look like 0x88xxxxxx is reported -- if that count is zero
the search method is broken, not the file.
"""
import struct
import sys
from collections import Counter

BASE = r"E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1"
FILES = {
    "xmedia": BASE + r"\ppc_func_mappings_xmedia.bin",
    "speech": BASE + r"\ppc_func_mappings_speech.bin",
    "main":   BASE + r"\ppc_func_mappings.bin",
}
TARGETS = [0x88050800, 0x88050388, 0x88050000, 0x8824873C, 0x890A0000, 0x82A6FBC0]

for tag, path in FILES.items():
    try:
        data = open(path, "rb").read()
    except OSError as e:
        print("%-7s SKIP %s" % (tag, e))
        continue
    print("=" * 70)
    print("%-7s %s  %d B" % (tag, path.rsplit("\\", 1)[-1], len(data)))
    # every 4-byte aligned window: the file may or may not be 4-aligned overall,
    # so scan all 4 offsets and union.  A hit at offset%4 != 0 is reported too.
    for t in TARGETS:
        needle = struct.pack("<I", t)
        hits = []
        off = 0
        while True:
            i = data.find(needle, off)
            if i < 0:
                break
            hits.append(i)
            off = i + 1
        tag4 = "".join(("%d " % (h % 4)) for h in hits[:6])
        print("  %08X  hits=%-4d  offsets=%s" % (t, len(hits), tag4 if hits else "-"))

    # positive control: how many distinct 32-bit values in the 0x88xxxxxx range
    # appear at all?  Zero would mean the method, not the file, is at fault.
    counts = Counter()
    for off in range(4):
        buf = data[off:]
        for (v,) in struct.iter_unpack("<I", buf[:len(buf) & ~3]):
            if 0x88000000 <= v <= 0x88FFFFFF:
                counts[v] += 1
    print("  POSITIVE CONTROL: %d distinct values in 0x88000000..0x88FFFFFF, "
          "%d total slots" % (len(counts), sum(counts.values())))
    if counts:
        top = sorted(counts)[:3] + sorted(counts)[-3:]
        print("    lowest=%s  highest=%s" % (" ".join("%08X" % v for v in top[:3]),
                                             " ".join("%08X" % v for v in top[3:])))
    print("  0x88050800 in the 0x88xxxxxx population: %s"
          % ("YES" if 0x88050800 in counts else "NO"))
