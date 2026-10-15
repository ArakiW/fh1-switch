"""Name the four functions that own all 209 call sites of sub_824E2E48.

209 call sites collapsing onto 4 distinct enclosing functions means the callee is a
library primitive with a handful of real users, not a 209-way mystery.  None of the
four is in the executed-function union, which under the positive-only rule means
"unresolved", NOT "never called" -- they are all below the union's frequency floor.

So the output is: the four owners, their call-site counts, and a note that picking
between them needs a dedicated counter.
"""
import collections
import re
from pathlib import Path

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
TARGET = "sub_824E2E48"
DEF = re.compile(r"^DEFINE_REX_FUNC\((sub_([0-9A-Fa-f]+))\)\s*\{", re.M)
CALL = re.compile(re.escape(TARGET) + r"\(ctx, base\);")

per = collections.defaultdict(list)
for f in sorted(GEN.glob("pinyon_shift_recomp.*.cpp")):
    src = f.read_text(encoding="utf-8", errors="replace")
    defs = [(m.start(), m.group(1)) for m in DEF.finditer(src)]
    for m in re.finditer(CALL, src):
        best = None
        for pos, name in defs:
            if pos <= m.start():
                best = name
            else:
                break
        if best:
            per[best].append((f.name, src.count("\n", 0, m.start()) + 1))

print("=== the %d functions that own all 209 call sites of %s ===" % (len(per), TARGET))
for name in sorted(per, key=lambda n: -len(per[n])):
    sites = per[name]
    files = collections.Counter(f for f, _ in sites)
    print()
    print("  %-16s call sites=%d  in %d file(s)" % (name, len(sites), len(files)))
    for f, l in sites[:8]:
        print("      %s:%d" % (f, l))
    if len(sites) > 8:
        print("      ... and %d more" % (len(sites) - 8))
print()
print("  Their addresses, for reference:")
for name in sorted(per, key=lambda n: -len(per[n])):
    print("    %s = 0x%s" % (name, name[4:]))