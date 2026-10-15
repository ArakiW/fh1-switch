#!/usr/bin/env python3
"""Extend the chain one level: which call site of sub_824E2E48 is live?

The same method that just worked one level up, applied to the next link.  The chain
so far, all measured:

    <unknown caller>
      -> sub_824E2E48(out_u16, name_ptr)      recomp.218.cpp:2324 is the live call
           -> sub_82C06AD8(out, table, name)  ALL 908 calls come from ONE site,
                                                0x82C06AF8
                -> sub_82CFC530(name)         100% of name pointers are UNCOMMITTED
                                               at call time (AT-CALL split)

sub_82C06AD8 has 9 call sites and exactly 1 was live.  sub_824E2E48 has 209, so
the same reduction should collapse it to a small set -- and each survivor is a place
in the guest's own source to read next.

The reduction is done with the executed-function union, NOT the last ring: the ring
is a rolling 1024-entry window of ~574k, so a function that ran early and stopped is
absent from the last window while being present in the union.  A previous pass of
this investigation read "0" out of the last window and voided a report over it.

Positive control: the callee itself must appear in the union, and the mapping from
call site to enclosing function must be non-empty.  A "0 call sites" result from
this script is a parsing failure, not a fact about the guest.
"""
import collections
import re
import sys
from pathlib import Path

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
CC = Path(r"E:\AI\FH1_SWITCH\eden-test\runs\hotglobal-20261006-065612\fh1_call_census.log")
TARGET = sys.argv[1] if len(sys.argv) > 1 else "sub_824E2E48"

DEF = re.compile(r"^DEFINE_REX_FUNC\((sub_([0-9A-Fa-f]+))\)\s*\{", re.M)
CALL = re.compile(re.escape(TARGET) + r"\(ctx, base\);")

# --- union census ----------------------------------------------------------
txt = CC.read_text(encoding="utf-8", errors="replace")
starts = [m.end() for m in re.finditer(
    r"PC-SAMPLE entries=(\d+) samples=(\d+) stride=(\d+) ring=(\d+)", txt)]
union = collections.Counter()
snap = 0
for end in starts:
    rows = []
    for ln in txt[end:].splitlines():
        m = re.match(r"\s*i=\d+\s+fn=(\S+)\s+base=", ln)
        if not m:
            if rows:
                break
            continue
        rows.append(m.group(1))
    if rows:
        snap += 1
        union.update(rows)
print("=== union census: %d snapshots, %d distinct names ===" % (snap, len(union)))
if TARGET not in union:
    print("  CONTROL FAILED: %s absent from the union; the ring parse is wrong" % TARGET)
    raise SystemExit(1)
print("  CONTROL OK: %s present (%d rows across the union)" % (TARGET, union[TARGET]))
print()

# --- map each call site to its enclosing function ---------------------------
results = []
n_calls = 0
for f in sorted(GEN.glob("pinyon_shift_recomp.*.cpp")):
    src = f.read_text(encoding="utf-8", errors="replace")
    defs = [(m.start(), m.group(1)) for m in DEF.finditer(src)]
    if not defs:
        continue
    for m in re.finditer(CALL, src):
        n_calls += 1
        best = None
        for pos, name in defs:
            if pos <= m.start():
                best = name
            else:
                break
        if best:
            results.append((best, f.name, src.count("\n", 0, m.start()) + 1))

print("=== call sites of %s ===" % TARGET)
print("  total call sites found     : %d" % n_calls)
print("  mapped to an enclosing fn  : %d" % len(results))
print("  distinct enclosing fns     : %d" % len({r[0] for r in results}))
if not results:
    print("  CONTROL FAILED: no call site could be mapped; the parse is wrong.")
    raise SystemExit(1)
print()

live = collections.Counter()
for name, fname, line in results:
    live[name] += union.get(name, 0)
n_live = sum(1 for n in live if live[n] > 0)
print("=== of those, the ones the guest actually ran (present in the union) ===")
print("  enclosing functions with a non-zero union count: %d" % n_live)
for name, cnt in live.most_common():
    if cnt == 0:
        continue
    sites = sorted("%s:%d" % (f, l) for n, f, l in results if n == name)
    print("    %-16s union_rows=%-6d called from %s" % (name, cnt, ", ".join(sites[:4])))
print()
zero = [n for n in live if live[n] == 0]
if zero:
    print("  %d enclosing functions have a 0 union count." % len(zero))
    print("  THAT IS NOT PROOF THEY NEVER RAN: the union is a sample of 89 ring")
    print("  windows, so a function that ran once early and stopped can be absent")
    print("  from every one of them.  Only the non-zero list above is usable.")
