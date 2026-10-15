#!/usr/bin/env python3
"""Is the "102 cluster" the guest reading the pages immediately after its last grant?

The 102 cluster appears in every run, always exactly 102 times, always in the virtual
arena, always at a moving address.  If it is the guest iterating a fixed-entry array whose
backing was never granted, then in each run the cluster's page should sit just above the
highest base the host ever granted, by roughly 102 pages (417,792 B).

This is testable against data already on disk: the guest's own `AR grant` lines name every
range the host handed out, and Eden's log names the faulting page.  No rebuild, no run.

If the hypothesis holds, a pre-commit of the band covering that gap is a candidate FIX and
the exact band can be computed rather than guessed.  If it does not hold, pre-committing
that band is another guess on top of a guess, and the earlier lesson applies: the previous
two pre-commits were tuned to where the sweep STARTS, and extending forward blindly is how
you end up reserving 98 MiB for a walk that only wanted 713 KB.

Positive control: the AR grant list must be non-empty and Eden's log must contain at least
one unmapped access.  Either missing and the comparison is void.
"""
import re
import sys
from pathlib import Path

RUN = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(
    r"E:\AI\FH1_SWITCH\eden-test\runs\nd2_01-20261005-154446")
trace = RUN / "fh1_trace.log"
eden = RUN / "eden_log.RUN.txt"

if not trace.exists() or not eden.exists():
    print("MISSING inputs under %s" % RUN)
    raise SystemExit(1)

grants = []
for ln in trace.read_text(encoding="utf-8", errors="replace").splitlines():
    m = re.search(r"AR grant base=([0-9A-Fa-f]+) size=([0-9A-fA-F]+)", ln)
    if m:
        grants.append((int(m.group(1), 16), int(m.group(2), 16)))
print("=== run: %s ===" % RUN.name)
print("  AR grant lines: %d" % len(grants))
if not grants:
    print("  CONTROL FAILED: no grants -- void")
    raise SystemExit(1)

# The virtual arena is the [0x0, 0x40000000) view; the physical one is elsewhere.
vgrants = sorted(g for g in grants if g[0] < 0x40000000)
top = max(b + s for b, s in vgrants)
print("  grants in the virtual view: %d" % len(vgrants))
print("  highest byte granted (virtual view): 0x%08X" % top)
print("  highest page granted:               0x%08X" % (top & ~0xFFF))

pages = {}
for ln in eden.read_text(encoding="utf-8", errors="replace").splitlines():
    m = re.search(r"Unmapped (?:Read|Write)\d+ @ 0x([0-9A-Fa-f]{16})", ln)
    if not m:
        continue
    a = int(m.group(1), 16)
    if 0x100000000 <= a < 0x140000000:
        gva = a - 0x100000000
        p = gva & ~0xFFF
        pages[p] = pages.get(p, 0) + 1
if not pages:
    print("  CONTROL FAILED: no unmapped access in the virtual arena -- void")
    raise SystemExit(1)

print()
print("  unmapped pages in the virtual arena, and their distance above the last grant:")
print("    %-12s %7s %14s   %s" % ("page", "hits", "delta_pages", "reading"))
for p, c in sorted(pages.items(), key=lambda kv: -kv[1]):
    d = (p - (top & ~0xFFF)) // 0x1000
    mark = "  <== just above the last grant" if 0 <= d <= 256 else ""
    print("    0x%08X  %7d %14d   %s%s" % (p, c, d, {8: "Read", 16: "Read", 32: "Read", 64: "Read"}.get(c, "?"), mark))

print()
band = [p for p in pages if (p - (top & ~0xFFF)) // 0x1000 > 0]
if band:
    lo = min(band)
    hi = max(band) + 0x1000
    print("  pages ABOVE the last grant span 0x%08X-0x%08X  (%.1f MiB)" % (lo, hi, (hi - lo) / 1048576.0))
    print("  a pre-commit would have to cover from the last granted page up to here, i.e.")
    print("    0x%08X - 0x%08X" % (top & ~0xFFF, hi))
    print("  NOTE the distance, not just the start.  The previous pre-commits were sized by")
    print("  where a WALK starts; this is a FIXED-COUNT read, so the size should be the count")
    print("  times the page size, not a guess.")
