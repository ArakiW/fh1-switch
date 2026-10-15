#!/usr/bin/env python3
"""Name the host code that reads the never-allocated guest range.

Run with -IgnoreMemoryAborts=false, Eden prints a host backtrace for every access
to an unbacked guest page.  This script pulls the backtraces that belong to the
gap range ONLY (host address 0x100000000 + 0x30026000..0x3006A000) and reports
how many distinct call stacks produced them.

Two things this deliberately does NOT do:
  * It does not count fault LINES to infer guest behaviour.  Earlier rounds of
    this project read "exactly 1024 faults per page" as an emulator artifact and
    built a whole root-cause narrative on it.  That was wrong: the guest really
    does issue one 32-bit read per dword, all distinct.  Line counts are an
    amplifier, distinct addresses are not.
  * It does not pick the FIRST backtrace and call it the answer.  The guest is
    multi-threaded and Eden interleaves; the honest output is the full histogram
    with counts, so a single dominant stack can be distinguished from a smear.
"""
import re
import sys
from collections import Counter

LOG = sys.argv[1] if len(sys.argv) > 1 else (
    r"E:\AI\FH1_SWITCH\eden-test\runs\gapsweep-*\eden_log.RUN.txt")

import glob
if "*" in LOG:
    hits = sorted(glob.glob(LOG))
    if not hits:
        print("no log matched", LOG)
        sys.exit(1)
    LOG = hits[-1]
    print("(using %s)" % LOG)

HOST_BASE = 0x100000000
GAP_LO = 0x30026000
GAP_HI = 0x3006A000
# 0x30024000 is the floor too: different runs start the sweep at 0x30024000 or
# 0x30026000 depending on where the bump allocator stopped, so anchoring on
# 0x30026000 would silently drop a whole run's data.
SCAN_LO = 0x30024000
SCAN_HI = GAP_HI
WINDOW = 40          # lines to look at after a gap fault

ts = re.compile(r"^\[\s*([0-9.]+)\s*\]")
fault = re.compile(r"Unmapped (Read|Write)(\d+) @ (0x[0-9A-Fa-f]+)")
hexre = re.compile(r"0x[0-9A-Fa-f]+")

lines = open(LOG, "r", encoding="utf-8", errors="replace").read().splitlines()

gap_idx = []
for i, ln in enumerate(lines):
    m = fault.search(ln)
    if not m:
        continue
    addr = int(m.group(3), 16)
    if not (HOST_BASE <= addr < HOST_BASE + 0x40000000):
        continue
    g = addr - HOST_BASE
    if SCAN_LO <= g < SCAN_HI:
        gap_idx.append(i)

print("log:", LOG)
print("lines:", len(lines))
print("gap faults found: %d   (guest %08X..%08X)" % (len(gap_idx), SCAN_LO, SCAN_HI))
if not gap_idx:
    print("NO GAP FAULTS.  Either the guest never got there this run, or -IgnoreMemoryAborts")
    print("was left at its default 'true'.  Check the run tag and the flag.")
    sys.exit(0)

# time span
def tstamp(i):
    m = ts.match(lines[i])
    return float(m.group(1)) if m else None
t0, t1 = tstamp(gap_idx[0]), tstamp(gap_idx[-1])
print("gap fault time span: t=%s .. t=%s" % (t0, t1))
print()

# Collect the traceback block after each gap fault and count distinct stacks.
sigs = Counter()
examples = {}
examined = 0
for i in gap_idx:
    if examined >= 400:          # bounded: 400 faults is plenty for a histogram
        break
    examined += 1
    block = []
    for j in range(i, min(i + WINDOW, len(lines))):
        if j > i and fault.search(lines[j]) and not ts.match(lines[j]):
            break
        block.append(lines[j])
    # drop the fault line itself, drop empty, normalise every address away
    body = [hexre.sub("0xA", ln) for ln in block[1:] if ln.strip()]
    if not body:
        continue
    sig = " | ".join(body)
    sigs[sig] += 1
    examples.setdefault(sig, block[1:])

print("examined %d gap faults, %d distinct call stacks" % (examined, len(sigs)))
print()
for n, (sig, cnt) in enumerate(sigs.most_common(4), 1):
    print("=" * 78)
    print("STACK #%d  --  %d of %d examined faults (%.1f%%)"
          % (n, cnt, examined, 100.0 * cnt / examined))
    print("=" * 78)
    for ln in examples[sig][:28]:
        print("   " + ln)
    print()
