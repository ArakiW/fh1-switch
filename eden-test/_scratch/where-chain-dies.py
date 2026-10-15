#!/usr/bin/env python3
"""Where does the consumer chain die?

The ring's consumer is sub_82C01290.  It has exactly one caller, sub_82C09C98,
which in turn has exactly two call sites.  The producer sub_82C010A0 was observed
13 times in the PC ring and the consumer 0 times, so the chain is broken somewhere
between them.  This walks the whole chain and reports a PC-sample count for every
link, so the break is located by measurement rather than by reading more code.

Positive control: sub_82441690 must be non-zero (18 samples were seen), because both
the producer and the consumer call it.  If that is 0 the ring data is unusable.
"""
import re
import sys
from collections import Counter
from pathlib import Path

LOG = Path(r"E:\AI\FH1_SWITCH\eden-test\runs\longrun-20261005-115630\fh1_call_census.log")
GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
LINE = re.compile(r"^\s+i=(\d+)\s+fn=(\S+)")
DEFN = re.compile(r"DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]+)\)")

# ---- 1. the PC ring ---------------------------------------------------------
counts = Counter()
cur = 0
with LOG.open("r", encoding="utf-8", errors="replace") as fh:
    for line in fh:
        m = LINE.match(line.rstrip("\n"))
        if m:
            counts[m.group(2)] += 1
            cur += 1
print("PC samples collected: %d across %d distinct functions" % (cur, len(counts)))
print("positive control sub_82441690 = %d (must be > 0)" % counts.get("sub_82441690", 0))
print()

# ---- 2. the static call chain ----------------------------------------------
files = sorted(GEN.glob("pinyon_shift_recomp.*.cpp"))
src = {p.name: p.read_text(encoding="utf-8", errors="replace") for p in files}

def callers_of(name):
    """Direct call sites of `name`, as (enclosing function, file:line)."""
    out = []
    pat = re.compile(re.escape(name) + r"\(ctx, base\)")
    for fname, text in src.items():
        fn = None
        for i, line in enumerate(text.splitlines(), 1):
            m = DEFN.search(line)
            if m:
                fn = m.group(1)
            if pat.search(line):
                out.append((fn, "%s:%d" % (fname, i)))
    return out

CHAIN = ["sub_82C01290", "sub_82C09C98"]
seen = set()
for target in CHAIN:
    if target in seen:
        continue
    seen.add(target)
    print("=" * 72)
    print("%s   PC samples: %d" % (target, counts.get(target, 0)))
    c = callers_of(target)
    if not c:
        print("   no direct call site found  ->  this is a top-level entry")
    for fn, loc in c:
        print("   called from %-16s  at %s" % (fn, loc))
        print("      %s PC samples: %d" % (fn, counts.get(fn, 0)))
    print()

print("=" * 72)
print("producer / consumer / shared helper, side by side:")
for n in ("sub_82C010A0", "sub_82C01290", "sub_82C09C98", "sub_82441690", "sub_82A74820"):
    print("  %-16s %8d" % (n, counts.get(n, 0)))
