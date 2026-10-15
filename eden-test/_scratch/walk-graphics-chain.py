#!/usr/bin/env python3
"""Walk the guest's graphics bring-up chain upward until it stops being greppable.

Established by the two earlier scripts, all with passing positive controls:
  sub_829FD808 -> sub_829FD1D8 -> VdInitializeEngines / VdSetGraphicsInterruptCallback
  sub_829FD808 -> sub_829EE7B8 -> VdInitializeRingBuffer
and no indirect entries anywhere in that chain (every hop is a greppable
`sub_XXXX(ctx, base);`).

The run never calls any Vd* export, so it never enters sub_829FD808.  This walks
upward from there: the last level with exactly one caller is the outermost guest code
that still has to run for a frame to be possible.  When a level has no caller, or more
than a handful, the chain has reached a function-pointer entry and static analysis stops
-- and that boundary is itself the answer worth recording, because it says the next step
has to be dynamic.

Positive control: the direct-call form must match many sites overall (>100000 here);
if it matches nothing the whole walk is void.

Usage: walk-graphics-chain.py [levels] [path/to/generated/default]
"""
import re
import sys
from collections import defaultdict
from pathlib import Path

LEVELS = int(sys.argv[1]) if len(sys.argv) > 1 else 6
GEN = Path(sys.argv[2]) if len(sys.argv) > 2 else Path(
    r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")

FUNC = re.compile(r"^DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]+)\) \{", re.M)
RE_DIRECT = re.compile(r"^\s*(sub_[0-9A-Fa-f]+)\(ctx, base\);", re.M)

texts = {}
entries = {}
for f in sorted(GEN.glob("pinyon_shift_recomp.*.cpp")):
    txt = f.read_text(encoding="utf-8", errors="replace")
    texts[f] = txt
    for m in FUNC.finditer(txt):
        entries[m.group(1)] = (f, txt.count("\n", 0, m.start()) + 1)

# One pass: (callee -> [(caller, file, line)]) and (caller -> file/line)
callers = defaultdict(list)
caller_of = {}
total = 0
for f, txt in texts.items():
    funcs = [(m.start(), m.group(1)) for m in FUNC.finditer(txt)]
    for m in RE_DIRECT.finditer(txt):
        total += 1
        callee = m.group(1)
        host = None
        for pos, nm in funcs:
            if pos <= m.start():
                host = nm
            else:
                break
        if host:
            callers[callee].append((host, f.name, txt.count("\n", 0, m.start()) + 1))
            caller_of.setdefault(host, (f.name, txt.count("\n", 0, m.start()) + 1))

print("=== graphics bring-up chain, walking up ===")
print("  %d files, %d functions, %d direct call sites" % (len(texts), len(entries), total))
if total < 100000:
    print("  CONTROL FAILED: direct-call form matched only %d sites -- form is wrong" % total)
    raise SystemExit(1)
print("  CONTROL OK\n")

cur = {"sub_829FD808"}
seen = set()
for lvl in range(1, LEVELS + 1):
    print("--- level %d ---" % lvl)
    nxt = set()
    for t in sorted(cur):
        if t in seen:
            continue
        seen.add(t)
        cs = callers.get(t, [])
        uniq = sorted({c[0] for c in cs})
        where = entries.get(t)
        loc = ("%s:%d" % (where[0].name, where[1])) if where else "(not in tree)"
        print("  %-16s @ %-34s callers=%d" % (t, loc, len(uniq)))
        for c in uniq[:6]:
            w = caller_of.get(c)
            print("        <- %-16s %s" % (c, ("%s:%d" % w) if w else ""))
        if len(uniq) == 0:
            print("        *** NO direct caller: the chain has reached a function-pointer entry.")
            print("            Static analysis stops here; the next step must be dynamic. ***")
            cur = set()
            break
        if len(uniq) > 12:
            print("        *** %d callers: this is a shared utility, not a bring-up chain step." % len(uniq))
        nxt.update(uniq)
    if not nxt or not cur:
        break
    cur = nxt
    print()
