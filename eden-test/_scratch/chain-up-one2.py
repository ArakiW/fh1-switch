"""Which call sites of sub_824E2E48 have an enclosing function the guest ran?

The previous attempt specified the control wrong.  It demanded that the CALLEE
appear in the executed-function union -- but sub_824E2E48 is exactly the kind of
low-traffic function that a 1024-entry rolling window over 1.07M entries can miss
(measured: 98.5% chance of being absent from 18 snapshots).  Requiring it in the
sample made the control fail for a reason that says nothing about the method.

The valid direction is the positive one, and it needs no such thing:
    'enclosing function IS in the union'  =>  the guest ran it  =>  its call site is live.
Absence proves nothing and is NOT used to eliminate candidates here.  The output
therefore reports only the non-zero list, and states how many candidates the
positive direction failed to resolve -- which is a real limit of the method, not a
result about the guest.
"""
import collections
import re
import sys
from pathlib import Path

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
CC = Path(r"E:\AI\FH1_SWITCH\eden-test\runs\hotglobal-20261006-065612\fh1_call_census.log")
TARGET = "sub_824E2E48"

txt = CC.read_text(encoding="utf-8", errors="replace")
starts = [m.end() for m in re.finditer(
    r"PC-SAMPLE entries=(\d+) samples=(\d+) stride=(\d+) ring=(\d+)", txt)]
union = collections.Counter()
for end in starts:
    rows = []
    for ln in txt[end:].splitlines():
        m = re.match(r"\s*i=\d+\s+fn=(\S+)\s+base=", ln)
        if not m:
            if rows:
                break
            continue
        rows.append(m.group(1))
    union.update(rows)
print("=== executed-function union: %d snapshots, %d names ===" % (len(starts), len(union)))
if not union:
    print("  CONTROL FAILED: empty union")
    raise SystemExit(1)
print("  CONTROL OK -- the union has content, so the positive direction is usable")
print()

DEF = re.compile(r"^DEFINE_REX_FUNC\((sub_([0-9A-Fa-f]+))\)\s*\{", re.M)
CALL = re.compile(re.escape(TARGET) + r"\(ctx, base\);")
results = []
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
            results.append((best, f.name, src.count("\n", 0, m.start()) + 1))

print("=== call sites of %s ===" % TARGET)
print("  call sites                 : %d" % len(results))
print("  distinct enclosing fns     : %d" % len({r[0] for r in results}))
print()

live = collections.Counter()
for name, _, _ in results:
    live[name] += union.get(name, 0)

hit = [(n, c) for n, c in live.items() if c > 0]
miss = [n for n, c in live.items() if c == 0]
print("=== enclosing functions CONFIRMED run (present in the union) ===")
if not hit:
    print("  none -- the positive direction resolved nothing for this callee.")
    print("  (sub_824E2E48 itself is absent too, so nothing about it is pinned down.)")
else:
    for n, c in sorted(hit, key=lambda kv: -kv[1]):
        sites = sorted("%s:%d" % (f, l) for nm, f, l in results if nm == n)
        print("  %-16s union_rows=%-6d sites: %s" % (n, c, ", ".join(sites[:3])))
print()
print("=== NOT confirmed: %d enclosing functions with a 0 union count ===" % len(miss))
print("  These are NOT eliminated.  The union is a frequency-biased sample of a")
print("  1024-entry rolling window; absence from it is the expected result for any")
print("  function below ~0.1%% of traffic.  Only a dedicated counter -- like the")
print("  STRPROBE one, which does not go through the ring -- can settle those.")