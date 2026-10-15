#!/usr/bin/env python3
"""Where does the recompiled guest call the five Vd* graphics exports?

PLAN.md lists five Vd* imports "actually referenced by the recompiled FH1 objects"
(nm -u obj-aarch64):
    VdEnableDisableClockGating  VdInitializeEngines  VdInitializeRingBuffer
    VdQueryVideoFlags          VdSetGraphicsInterruptCallback

Static reference != runtime call.  The runtime census shows TOTAL absent for all of
them, so the guest never reaches these call sites.  This finds WHERE they are, which
names the guest function the run stops short of.

Positive control: __imp__NtAllocateVirtualMemory is called 12 times at runtime, so the
call form used here MUST find it.  If it does not, the search is wrong and every result
below is void.

Usage: find-vd-callsites.py [path/to/generated/default]
"""
import re
import sys
from collections import defaultdict
from pathlib import Path

GEN = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(
    r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")

TARGETS = ["VdInitializeEngines", "VdEnableDisableClockGating", "VdQueryVideoFlags",
           "VdSetGraphicsInterruptCallback", "VdInitializeRingBuffer"]
CONTROL = "NtAllocateVirtualMemory"

FUNC = re.compile(r"^DEFINE_REX_FUNC\((\w+)\) \{", re.M)
# A call site is the shim invocation, e.g.  __imp__VdInitializeEngines(ctx, base);
RE_CALL = re.compile(r"__imp__(Vd\w+|NtAllocateVirtualMemory)\s*\(")

hits = defaultdict(list)     # name -> [(func, file, line, enclosing-loc)]
files = sorted(GEN.glob("pinyon_shift_recomp.*.cpp"))
nfun = 0
for f in files:
    txt = f.read_text(encoding="utf-8", errors="replace")
    funcs = [(m.start(), m.group(1)) for m in FUNC.finditer(txt)]
    nfun += len(funcs)
    for m in RE_CALL.finditer(txt):
        name = m.group(1)
        host = None
        for pos, nm in funcs:
            if pos <= m.start():
                host = nm
            else:
                break
        if host is None:
            continue
        # the nearest "loc_XXXX:" label above the call site is the guest pc
        locs = [(mm.start(), mm.group(1)) for mm in re.finditer(r"^(loc_[0-9A-Fa-f]+):", txt, re.M)]
        loc = "-"
        for pos, lnm in locs:
            if pos <= m.start():
                loc = lnm
            else:
                break
        hits[name].append((host, f.name, txt.count("\n", 0, m.start()) + 1, loc))

print("=== %s ===" % GEN)
print("  scanned %d files, %d DEFINE_REX_FUNC" % (len(files), nfun))
print()
print("=== POSITIVE CONTROL: %s (12 calls at runtime) ===" % CONTROL)
ctl = hits.get(CONTROL, [])
print("  call sites found: %d" % len(ctl))
if not ctl:
    print("  CONTROL FAILED -- the call form is wrong, every result below is void")
    raise SystemExit(1)
for h, fn, line, loc in ctl[:4]:
    print("      %-16s %s:%d  (%s)" % (h, fn, line, loc))
print("  CONTROL OK\n")

print("=== the five Vd* graphics exports ===")
for t in TARGETS:
    hs = hits.get(t, [])
    print("  %-34s %d call site(s)" % (t, len(hs)))
    for h, fn, line, loc in hs:
        print("        %-16s %s:%d  guest pc %s" % (h, fn, line, loc))
    if not hs:
        print("        *** no call site in the recompiled sources at all ***")
    print()

# If several Vd* live in the same function, that function is the guest's graphics
# bring-up and is the thing the run never reaches.
byp = defaultdict(set)
for t in TARGETS:
    for h, _fn, _line, _loc in hits.get(t, []):
        byp[t].add(h)
print("=== which function carries the most Vd* call sites ===")
score = defaultdict(int)
for t, hs in byp.items():
    for h in hs:
        score[h] += 1
if not score:
    print("  (none -- the guest never contains a Vd* call site in this tree)")
for h, n in sorted(score.items(), key=lambda kv: -kv[1]):
    print("      %-16s %d of the five" % (h, n))
