#!/usr/bin/env python3
"""Name the guest function behind every call site in the CHAIN block.

The counters print raw call-site addresses.  An address is a guest code address, and
the recomp tree is indexed by entry address, so "which function contains 0x82CFC614"
is just "the largest entry <= it" across all 233 TUs -- the same reduction that
resolved 0x82C06AF8 to sub_82C06AD8.

The report is sorted by call count descending, because the point of the exercise is
to find who supplies the object pointer on the HOT path, not who calls at all.  A site
at 2 calls inside a 204-times-inlined block is noise next to a site at 408.

Positive control: 0x82C06AF8 must resolve to sub_82C06AD8, which is a hand-read fact
from this session.  If it does not, the resolver is wrong and nothing below it counts.
"""
import collections
import re
import sys
from pathlib import Path

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
CC = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(
    r"E:\AI\FH1_SWITCH\eden-test\runs\hotglobal-20261006-084759\fh1_call_census.log")
u32 = lambda x: x & 0xFFFFFFFF
DEF = re.compile(r"^DEFINE_REX_FUNC\((sub_([0-9A-Fa-f]+))\)\s*\{", re.M)

entries = []
for f in sorted(GEN.glob("pinyon_shift_recomp.*.cpp")):
    txt = f.read_text(encoding="utf-8", errors="replace")
    for m in DEF.finditer(txt):
        entries.append((int(m.group(2), 16), m.group(1), f.name,
                        txt.count("\n", 0, m.start()) + 1))
entries.sort()
print("=== parsed %d DEFINE_REX_FUNC entries ===" % len(entries))
if not entries:
    print("CONTROL FAILED: nothing parsed")
    raise SystemExit(1)


def owner(addr):
    lo, hi = 0, len(entries) - 1
    best = None
    while lo <= hi:
        mid = (lo + hi) // 2
        if entries[mid][0] <= addr:
            best = entries[mid]
            lo = mid + 1
        else:
            hi = mid - 1
    return best


ctl = owner(0x82C06AF8)
print("=== positive control: 0x82C06AF8 -> %s (expected sub_82C06AD8) ===" %
      (ctl[1] if ctl else "none"))
if not ctl or ctl[1] != "sub_82C06AD8":
    print("  CONTROL FAILED -- the resolver is wrong; nothing below counts.")
    raise SystemExit(1)
print("  CONTROL OK")
print()

# --- read the last CHAIN block ---------------------------------------------
lines = CC.read_text(encoding="utf-8", errors="replace").splitlines()
starts = [i for i, l in enumerate(lines) if l.strip().startswith("CHAIN sub_82C06AD8")]
if not starts:
    print("no CHAIN block"); raise SystemExit(1)
if not starts:
    print("no CHAIN block in %s" % CC)
    raise SystemExit(1)
s = starts[-1]
print("=== CHAIN block, last report (line %d) ===" % (s + 1))
level = None
rows = []
for ln in lines[s:]:
    t = ln.strip()
    m = re.match(r"CHAIN (\S+)\s+\(hop [^)]*\):\s*total_calls=(\d+)\s+distinct_sites_shown=(\d+)(.*?)\s*shown_calls=(\d+)(.*)$", t)
    if not m:
        # older format: "CHAIN <fn>  (hop N: ...): N distinct call sites"
        m = re.match(r"CHAIN (\S+)\s+\(hop [^)]*\):\s*(\d+) distinct call sites\s*$", t)
        if m:
            if level:
                rows.append(tuple(level))
            level = [m.group(1), -1, int(m.group(2)), "", -1, "", []]
            continue
    if m:
        if level:
            rows.append(tuple(level))
        level = [m.group(1), int(m.group(2)), int(m.group(3)), m.group(4).strip(),
                 int(m.group(5)), m.group(6).strip(), []]
        continue
    m = re.match(r"SITE ([0-9A-Fa-f]{8}) calls=(\d+)", t)
    if m and level is not None:
        level[6].append((int(m.group(1), 16), int(m.group(2))))
    if t == "":
        break
if level:
    rows.append(tuple(level))

for name, total, shown, capnote, shown_calls, gapnote, sites in rows:
    print()
    print("  %-14s total_calls=%-6d sites_shown=%-4d shown_calls=%-6d" %
          (name, total, shown, shown_calls))
    if capnote:
        print("      %s" % capnote)
    if gapnote:
        print("      %s" % gapnote)
    if total == 0:
        print("      HOOK NEVER REACHED -- nothing concluded from this level")
        continue
    if not sites:
        print("      no SITE lines parsed")
        continue
    if total < 0:
        total = shown_calls = sum(c for _, c in sites)
    if capnote == "" and shown < total:
        capnote = "OLD FORMAT: total derived from the SITE lines"
    # aggregate by enclosing function
    per_fn = collections.Counter()
    per_sites = collections.defaultdict(list)
    for addr, calls in sites:
        o = owner(addr)
        fn = o[1] if o else "<unresolved>"
        per_fn[fn] += calls
        per_sites[fn].append((addr, calls, o))
    print("      by enclosing function, hottest first:")
    for fn, c in per_fn.most_common(8):
        ex = per_sites[fn][0]
        o = ex[2]
        print("        %-16s %6d calls   e.g. site %08X (+0x%X into it, %s:%d)"
              % (fn, c, ex[0], ex[0] - o[0] if o else 0, o[2] if o else "?", o[3] if o else 0))
