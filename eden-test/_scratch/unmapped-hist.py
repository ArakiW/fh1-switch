#!/usr/bin/env python3
"""Histogram of Eden's Unmapped guest accesses, bucketed by 4 KiB page.

Context: the previous wall was fixed by pre-committing 98 MiB of host memory for the
arena (unmapped accesses in that range fell 61,238 -> 102).  This script asks the
question that matters now: WHICH addresses are still unmapped, how many accesses hit
each, and when in the run do they start.

Positive control: the log must contain at least one "Unmapped" line AND at least one
"Backtrace" line if the guest ever trapped.  If "Unmapped" count is 0, the regex is
wrong and every number below is void.
"""
import re
import sys
from collections import Counter, defaultdict
from pathlib import Path

LOG = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(
    r"E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\log\eden_log.txt")

# The MMIO window Memory::AccessViolationCallback is installed over:
#   xmemory.cpp:267  MMIOHandler::Install(virtual_membase_, physical_membase_,
#                                        physical_membase_ + 0x1FFFFFFF, ...)
# fh1_trace.log records the actual bases: virtual 0x100000000, physical 0x200000000.
# So the window is [0x100000000, 0x3FFFFFFF].  Anything OUTSIDE it can never reach the
# probe no matter how the guard inside the callback is written -- a structurally
# impossible zero, not a tuning problem.
VIRT_BASE = 0x100000000
PHYS_BASE = 0x200000000
MMIO_HI = 0x3FFFFFFF

RE_UNMAPPED = re.compile(r"Unmapped (Read|Write)(\d+) @ (0x[0-9A-Fa-f]+)")
RE_TIME = re.compile(r"^\[\s*([0-9.]+)\]")
RE_TS = re.compile(r"^(\S+)\s+<(\w+)>")

text = LOG.read_text(encoding="utf-8", errors="replace")
lines = text.splitlines()
print("log: %s  %d lines" % (LOG.name, len(lines)))

hits = []
for ln in lines:
    m = RE_UNMAPPED.search(ln)
    if not m:
        continue
    t = RE_TIME.match(ln)
    hits.append((float(t.group(1)) if t else -1.0, m.group(1), int(m.group(2)),
                 int(m.group(3), 16), ln))

print("Unmapped lines matched: %d" % len(hits))
if not hits:
    print("!! zero -- regex or log is wrong, stop.")
    raise SystemExit(1)
print("Backtrace lines in log: %d" % text.count("Backtrace"))
print()

by_page = Counter(a & ~0xFFF for _, _, _, a, _ in hits)
by_kind = Counter(k for _, k, _, _, _ in hits)
by_size = Counter(s for _, _, s, _, _ in hits)
total = len(hits)

print("=== by kind : %s ===" % ", ".join("%s=%d" % (k, v) for k, v in by_kind.most_common()))
print("=== by width: %s ===" % ", ".join("%d-bit=%d" % (s, v) for s, v in by_size.most_common()))
print()
print("=== distinct 4 KiB pages touched: %d ===" % len(by_page))
print("  %-12s %8s %7s  %s" % ("page", "hits", "pct", "first/last emulated-second"))
first_t = {}
last_t = {}
for t, _, _, a, _ in hits:
    p = a & ~0xFFF
    first_t.setdefault(p, t)
    last_t[p] = t
for p, c in by_page.most_common(30):
    print("  0x%08X  %8d  %6.2f%%  %.1f .. %.1f" % (p, c, 100.0 * c / total,
                                                    first_t[p], last_t[p]))

print()
print("=== 4 KiB page 0x21E06B3000 : the tail-loop page ===")
sub = [(t, k, s, a) for t, k, s, a, _ in hits if (a & ~0xFFF) == 0x21E06B3000]
print("  hits: %d (%.1f%% of all unmapped)" % (len(sub), 100.0 * len(sub) / total))
if sub:
    print("  time span: %.1f .. %.1f s" % (min(s[0] for s in sub), max(s[0] for s in sub)))
    ex = Counter(a for _, _, _, a in sub)
    print("  distinct addresses inside page: %d" % len(ex))
    for a, c in ex.most_common(12):
        print("    0x%08X  x%d" % (a, c))

print()
print("=== reachable-by-the-callback?  window = [0x%08X, 0x%08X] ===" % (VIRT_BASE, MMIO_HI))
zones = Counter()
for _, _, _, a, _ in hits:
    if a < VIRT_BASE:
        zones["below virtual_membase_ (NULL / stack / small)"] += 1
    elif a < PHYS_BASE:
        zones["VIRTUAL arena  -> probe CAN reach (past the guard)"] += 1
    elif a <= MMIO_HI:
        zones["PHYSICAL arena -> probe CAN reach (needs the new branch)"] += 1
    else:
        zones["above physical_membase_+0x1FFFFFFF -> probe CANNOT reach"] += 1
for k, v in zones.most_common():
    print("  %-56s %7d  %6.2f%%" % (k, v, 100.0 * v / total))
inwin = zones["VIRTUAL arena  -> probe CAN reach (past the guard)"] + \
        zones["PHYSICAL arena -> probe CAN reach (needs the new branch)"]
print("  --> %.2f%% of all unmapped accesses are inside the callback window" % (100.0 * inwin / total))

print()
print("=== timeline: unmapped hits per 10 s bucket ===")
buck = defaultdict(int)
for t, _, _, _, _ in hits:
    buck[int(t // 10) * 10] += 1
for k in sorted(buck):
    print("  %4d-%4ds  %7d  %s" % (k, k + 10, buck[k], "#" * min(60, buck[k] // 50)))

print()
print("=== what values were being stored (top write payloads) ===")
wr = Counter()
for t, k, s, a, ln in hits:
    if k != "Write":
        continue
    m = re.search(r"= (0x[0-9A-Fa-f]+)", ln)
    if m:
        wr[int(m.group(1), 16)] += 1
for v, c in wr.most_common(15):
    print("  0x%016X  x%d" % (v, c))
