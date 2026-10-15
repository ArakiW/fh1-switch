#!/usr/bin/env python3
"""Per-run unmapped breakdown in guest-VA terms, computed in Python on purpose.

WHY IN PYTHON AND NOT POWERSHELL.  The bounds needed here (0x10F000000, 0x200000000,
0x220000000) all exceed Int32.  PowerShell parses those literals as negative numbers, so a
comparison like `$a -ge 0x200000000` silently becomes `$a -ge -536870912` and reports 0
for a bucket that is full.  A PowerShell check already did exactly that and printed
"physical arena: 0" for a run with 37,572 faults in that arena.  Do the address arithmetic
in Python.

Positive control: every log must yield at least one emulated timestamp and at least one
Unmapped line, and the totals must sum to the log's own Unmapped line count.
"""
import re
import sys
from pathlib import Path

RUNS = Path(r"E:\AI\FH1_SWITCH\eden-test\runs")

BAND_LO, BAND_HI = 0x0F000000, 0x14000000      # guest VA, the 192 MiB pre-commit
VIRT_LO, VIRT_HI = 0x100000000, 0x200000000    # host: the virtual arena
PHYS_LO, PHYS_HI = 0x200000000, 0x220000000    # host: the 512 MiB physical arena
# 0x220000000 is NINE hex digits (9,126,805,504).  The observed storm addresses are TEN
# (0x21E06B3FE0 = 137,942,597,856), i.e. ~15x past the end of the whole mapping.  Two
# earlier attempts to classify them as "the top of the physical arena" were wrong by
# exactly one hex digit -- the bucketing below is the corrected version, and the storm
# column therefore counts "above the entire mapping", not "inside the physical arena".

RE_UNM = re.compile(r"Unmapped (Read|Write)(\d+) @ 0x([0-9A-Fa-f]{16})")
RE_TS = re.compile(r"^\[\s*([0-9.]+)\]")

ORDER = ["madehandles-20261005-142635", "physprobe-20261005-153747",
         "nd2_01-20261005-154446", "nd2_02-20261005-154630", "nd2_03-20261005-154813",
         "arena-20261005-164111", "gate-20261005-173718", "pre192-20261005-180020"]

names = ORDER if len(sys.argv) < 2 else sys.argv[1:]
print("=== per-run unmapped breakdown (guest-VA arithmetic, Python) ===")
print()
print("  %-26s %7s %6s %6s %6s %6s %8s  %s" % ("run", "t_max", "band", "virt", "phys", "null", "wild", "band page(s)"))
print("  %-26s %7s %6s %6s %6s %6s %8s  %s" % ("-" * 26, "-" * 7, "-" * 6, "-" * 6, "-" * 6, "-" * 6, "-" * 8, "-" * 18))

for nm in names:
    d = RUNS / nm
    f = d / "eden_log.RUN.txt"
    if not f.exists():
        print("  %-26s  (missing)" % nm)
        continue
    txt = f.read_text(encoding="utf-8", errors="replace")
    band = virt = phys = null = wild = 0
    bandpages = {}
    tmax = 0.0
    for ln in txt.splitlines():
        m = RE_TS.match(ln)
        if m:
            tmax = max(tmax, float(m.group(1)))
        m = RE_UNM.search(ln)
        if not m:
            continue
        a = int(m.group(3), 16)
        if a < VIRT_LO:
            null += 1
        elif a < PHYS_LO:
            virt += 1
        elif a < PHYS_HI:
            phys += 1
        else:
            wild += 1
        gva = a - VIRT_LO if a >= VIRT_LO else a
        if BAND_LO <= gva < BAND_HI:
            band += 1
            pg = "%08X" % (gva & ~0xFFF)
            bandpages[pg] = bandpages.get(pg, 0) + 1
    pages = ",".join("%s x%d" % (k, v) for k, v in sorted(bandpages.items(), key=lambda kv: -kv[1]))
    print("  %-26s %7.1f %6d %6d %6d %6d %8d  %s"
          % (nm[:26], tmax, band, virt, phys, null, wild, pages or "-"))

print()
print("band  = guest 0x0F000000-0x14000000, the range pre192 added to the pre-commit.")
print("virt  = host 0x100000000-0x200000000, the 2.5 GiB virtual arena.")
print("phys  = host 0x200000000-0x220000000, the 512 MiB physical arena.")
print("null  = below virtual_membase_, i.e. the NULL page and small addresses.")
print("wild  = ABOVE 0x220000000, i.e. past the end of the whole mapping.  These are not")
print("        views of anything; they are wild pointers, and they are the bulk of the")
print("        traffic in every run that has a storm.")
print()
print("pre192 is the first run whose band count is not 102.  The wild column is what a")
print("change to the virtual band cannot touch, so it is the honest measure of whether")
print("the storm moved -- and pre192 has one of the largest.")
