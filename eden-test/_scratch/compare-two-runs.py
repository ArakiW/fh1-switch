#!/usr/bin/env python3
"""Compare two runs apples-to-apples: did the probe change slow the guest down?

The PHYS-UNMAPPED probe adds ONE comparison on a fault path.  If it fired zero times it
cannot plausibly cost anything, but "cannot plausibly" is not a measurement.  The
question this answers is: is the 4.6x gap in emulated-time-per-wall-second caused by
the change, or is this run simply different?

Method: for each log, report emulated seconds reached, wall time implied by the run
directory, and the per-second rate of each log line kind.  A regression caused by extra
work on a hot path shows up as the hot line kind getting MORE expensive, not as a
different mix.

Positive control: both logs must contain the emulated timestamp marker `[ N.N s]` and at
least one `Unmapped` line.  If either is empty the comparison is void.
"""
import re
import sys
from collections import Counter
from pathlib import Path

RUNS = [
    ("PRIOR  (madehandles, no probe)", Path(sys.argv[1])),
    ("CURRENT(physprobe,  probe added)", Path(sys.argv[2])),
]
RE_TS = re.compile(r"^\[\s*([0-9.]+)\]")
RE_KIND = re.compile(r"^\[\s*[0-9.]+\]\s+(\S+)\s+<(\w+)>")
RE_UNM = re.compile(r"Unmapped (Read|Write)(\d+) @ (0x[0-9A-Fa-f]+)")

for label, p in RUNS:
    if not p.exists():
        print("MISSING %s : %s" % (label, p))
        raise SystemExit(1)
    lines = p.read_text(encoding="utf-8", errors="replace").splitlines()
    ts = []
    kinds = Counter()
    unm = []
    for ln in lines:
        m = RE_TS.match(ln)
        if m:
            ts.append(float(m.group(1)))
        m2 = RE_KIND.match(ln)
        if m2:
            kinds["%s <%s>" % (m2.group(1), m2.group(2))] += 1
        m3 = RE_UNM.search(ln)
        if m3:
            unm.append((float(m.group(1)) if m else -1.0, m3.group(1),
                        int(m3.group(2)), int(m3.group(3), 16)))
    tmax = max(ts) if ts else 0.0
    print("=" * 78)
    print(label)
    print("  file            : %s" % p.name)
    print("  lines           : %d" % len(lines))
    print("  emulated t_max  : %.2f s" % tmax)
    if not ts or not unm:
        print("  CONTROL FAILED: no timestamps or no Unmapped lines -- void")
        raise SystemExit(1)
    print("  lines / emulated s : %.1f" % (len(lines) / max(tmax, 1e-9)))
    print("  unmapped total     : %d  (%.1f / emulated s)"
          % (len(unm), len(unm) / max(tmax, 1e-9)))
    print()
    print("  %-42s %8s %10s" % ("line kind", "count", "per emu-s"))
    for k, v in kinds.most_common(8):
        print("  %-42s %8d %10.2f" % (k, v, v / max(tmax, 1e-9)))
    print()
    print("  unmapped by kind: %s" % ", ".join(
        "%s=%d" % (k, c) for k, c in Counter(k for _, k, _, _ in unm).most_common()))
    pages = Counter(a & ~0xFFF for _, _, _, a in unm)
    print("  distinct pages  : %d" % len(pages))
    for pg, c in pages.most_common(6):
        span = [t for t, _, _, a in unm if (a & ~0xFFF) == pg]
        print("     0x%08X x%-7d  t=%.1f..%.1f  (%.1f/s)"
              % (pg, c, min(span), max(span), c / max(max(span) - min(span), 1e-9)))
print()
print("=" * 78)
print("Read the two blocks together.  A hot-path regression shows up as the SAME line")
print("kind getting more expensive per emulated second.  A different guest path shows up")
print("as a different MIX of line kinds, with the expensive one unchanged.")
