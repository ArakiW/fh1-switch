#!/usr/bin/env python3
"""Walk the consumer chain up to its root and print the whole thing with PC counts.

The previous script established that the ring's consumer sub_82C01290, its caller
sub_82C09C98, and that caller's two callers all have ZERO PC samples, while the
producer sub_82C010A0 has 13.  So the chain is dead end to end and the interesting
question is where it is supposed to start -- i.e. the top of the chain, the function
with no caller in the recompiled guest at all.

That top is found by walking callers upward until a function has none, then
reporting the chain with a PC-sample count per link so the "last place it is alive"
is a measurement.  Indirect callers are not resolved here: a link with no direct
caller but a non-zero PC count was reached indirectly, and that distinction is
printed explicitly rather than being silently treated as a root.
"""
import re
import sys
from collections import Counter
from pathlib import Path

LOG = Path(r"E:\AI\FH1_SWITCH\eden-test\runs\longrun-20261005-115630\fh1_call_census.log")
GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
LINE = re.compile(r"^\s+i=(\d+)\s+fn=(\S+)")
DEFN = re.compile(r"DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]+)\)")

counts = Counter()
with LOG.open("r", encoding="utf-8", errors="replace") as fh:
    for line in fh:
        m = LINE.match(line.rstrip("\n"))
        if m:
            counts[m.group(2)] += 1
print("PC samples: %d across %d distinct functions" % (sum(counts.values()), len(counts)))
print("positive control sub_82441690 = %d" % counts.get("sub_82441690", 0))
print()

src = {p.name: p.read_text(encoding="utf-8", errors="replace")
       for p in sorted(GEN.glob("pinyon_shift_recomp.*.cpp"))}

# build a direct-caller index in one pass
callers = {}
for fname, text in src.items():
    fn = None
    for line in text.splitlines():
        m = DEFN.search(line)
        if m:
            fn = m.group(1)
        for cm in re.finditer(r"\b(sub_[0-9A-Fa-f]+)\(ctx, base\)", line):
            callee = cm.group(1)
            if callee == fn:
                continue          # a self-recursive call is not a caller edge
            callers.setdefault(callee, set()).add(fn)
print("functions with at least one direct caller: %d" % len(callers))

CHAIN = ["sub_82C01290", "sub_82C09C98", "sub_82C09DD8", "sub_82C09F00"]
print()
print("walking UP from the consumer until a function has no direct caller:")
print()
seen = set()
frontier = list(CHAIN)
level = 0
while frontier and level < 12:
    nxt = []
    for fn in frontier:
        if fn in seen:
            continue
        seen.add(fn)
        cs = sorted(callers.get(fn, ()))
        n = counts.get(fn, 0)
        tag = "  <-- ALIVE" if n else ""
        print("%s%-18s PC=%-6d callers=%s%s" % ("  " * level, fn, n,
                                                 ",".join(cs) if cs else "(none)", tag))
        for c in cs:
            if c not in seen:
                nxt.append(c)
    frontier = nxt
    level += 1
    if not frontier:
        break

print()
print("=" * 72)
print("interpretation")
alive = [fn for fn in seen if counts.get(fn, 0)]
dead = [fn for fn in seen if not counts.get(fn, 0)]
print("  links examined : %d" % len(seen))
print("  with PC samples: %s" % (", ".join(sorted(alive)) or "NONE"))
print("  zero samples   : %d links" % len(dead))
if alive:
    print("  -> the chain is alive at %s and dead above it" % alive[0])
else:
    print("  -> the ENTIRE chain is dead. Nothing in it ever executes.")
