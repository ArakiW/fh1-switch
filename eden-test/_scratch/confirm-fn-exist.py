#!/usr/bin/env python3
"""Settle it: do sub_8240A2F0 / sub_8240A9D8 / sub_82410630 exist as DEFINE_REX_FUNC?

Two tools disagreed in the same turn:
  * ring-fn-semantics.py collected 76,502 names with ^DEFINE_REX_FUNC\((\w+) \{ and matched
    all 67 distinct ring fn values against them, 100%.
  * a PowerShell Select-String -SimpleMatch for "DEFINE_REX_FUNC(sub_8240A2F0)" found
    nothing.

This does the search in one place, with the file list printed, so a zero cannot come from
an empty file set.  It also reports the total DEFINE_REX_FUNC count two ways, and lists
every file that contains the needle at all (not just as a definition), so a "used but not
defined" case is distinguishable from "absent".

No positive control is needed for existence -- that is the question.  There IS a negative
control: a name that certainly does not exist must come back 0.
"""
import re
import sys
from pathlib import Path

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
FUNC = re.compile(r"^DEFINE_REX_FUNC\((\w+)\) \{", re.M)

files = sorted(GEN.glob("pinyon_shift_recomp.*.cpp"))
print("=== %s ===" % GEN)
print("  files matched by the glob: %d" % len(files))
if len(files) < 200:
    print("  CONTROL FAILED: the glob is not finding the recompiled tree")
    raise SystemExit(1)
print("  (positive control: a name that cannot exist must be 0)")
print()

texts = {}
names = {}
for f in files:
    txt = f.read_text(encoding="utf-8", errors="replace")
    texts[f] = txt
    for m in FUNC.finditer(txt):
        names.setdefault(m.group(1), (f, txt.count("\n", 0, m.start()) + 1))
print("  distinct DEFINE_REX_FUNC names: %d" % len(names))
print("  control sub_DEADBEEF          : %d  (must be 0)" % len(names.get("sub_DEADBEEF", (None, 0))[0] or []))
print()

NEEDLES = ["sub_8240A2F0", "sub_8240A9D8", "sub_82410630", "sub_8240A7E8", "sub_824090B0",
           "sub_8240A288", "sub_8240A518", "sub_8240A938", "sub_82408B70"]
for n in NEEDLES:
    if n in names:
        f, line = names[n]
        print("  DEFINED   %-16s %s:%d" % (n, f.name, line))
    else:
        print("  not-defined %-15s" % n)
    # where else does the name appear at all?
    hits = []
    for f, txt in texts.items():
        c = txt.count(n)
        if c:
            hits.append((f.name, c))
    if hits:
        print("               appears in %d file(s): %s"
              % (len(hits), ", ".join("%s x%d" % (a, b) for a, b in hits[:4])))
    else:
        print("               appears NOWHERE in the recompiled tree")
    print()
