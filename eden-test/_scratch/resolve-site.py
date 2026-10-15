#!/usr/bin/env python3
"""Resolve a guest address to the recompiled function that contains it.

STRPROBE reported `site=82C06AF8` on every row -- the caller's return address, so
that is the call site of sub_82CFC530.  Naming the enclosing function turns one
mystery address into a place in the guest's own source.

The function table is the set of `DEFINE_REX_FUNC(sub_XXXXXXXX)` definitions, and
the name encodes the entry address, so "which function contains VA" is just "the
largest entry address <= VA" across all 233 TUs.  A PowerShell pass over the same
files returned nothing at all, so this is done in Python.

Positive control: `sub_8240A9D8` is known to exist and is known to sit below the
target; and the nearest function must be one that actually exists.  Without that
check, a broken parse returns "nothing found" and that reads like a fact.
"""
import re
import sys
from pathlib import Path

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
TARGETS = [0x82C06AF8]

DEF = re.compile(r"^DEFINE_REX_FUNC\((sub_([0-9A-Fa-f]+))\)\s*\{", re.M)

entries = []   # (addr, name, file, line)
for f in sorted(GEN.glob("pinyon_shift_recomp.*.cpp")):
    txt = f.read_text(encoding="utf-8", errors="replace")
    for m in DEF.finditer(txt):
        name = m.group(1)
        addr = int(m.group(2), 16)
        line = txt.count("\n", 0, m.start()) + 1
        entries.append((addr, name, f.name, line))

print("=== parsed %d DEFINE_REX_FUNC entries across the guest TUs ===" % len(entries))
if not entries:
    print("  CONTROL FAILED: nothing parsed -- the pattern is wrong, not the answer")
    raise SystemExit(1)

# positive control
ctl = [e for e in entries if e[1] == "sub_8240A9D8"]
print("  control sub_8240A9D8 : %s" % ("found at 0x%X" % ctl[0][0] if ctl else "MISSING"))
if not ctl:
    raise SystemExit(1)
print("  CONTROL OK")
print()

# sanity: how far apart are consecutive entry addresses?
entries.sort()
gaps = [entries[i + 1][0] - entries[i][0] for i in range(len(entries) - 1)]
print("  entry count %d, min gap 0x%X, median gap 0x%X" % (len(entries), min(gaps), sorted(gaps)[len(gaps) // 2]))
print()

for t in TARGETS:
    below = [e for e in entries if e[0] <= t]
    above = [e for e in entries if e[0] > t]
    if not below:
        print("0x%08X : no function at or below it" % t)
        continue
    best = below[-1]
    nxt = above[0] if above else None
    print("0x%08X  ->  %s" % (t, best[1]))
    print("   entry  0x%08X   %s:%d" % (best[0], best[2], best[3]))
    print("   offset +0x%X" % (t - best[0]))
    if nxt:
        print("   next function %s at 0x%08X  (so the target is %d bytes before it)"
              % (nxt[1], nxt[0], nxt[0] - t))
        if nxt[0] - t > 0x20000:
            print("   <== WARNING: a %.0f KB gap is much larger than a function;"
                  " the target is probably NOT inside a recompiled function."
                  % ((nxt[0] - t) / 1024.0))
    else:
        print("   no function after it")
    print()
    # print the prologue of the enclosing function
    f = GEN / best[2]
    lines = f.read_text(encoding="utf-8", errors="replace").splitlines()
    print("   --- %s head ---" % best[2])
    for i in range(best[3] - 1, min(len(lines), best[3] + 16)):
        print("   %6d  %s" % (i + 1, lines[i].rstrip()))
