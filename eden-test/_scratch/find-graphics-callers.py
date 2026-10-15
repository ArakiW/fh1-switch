#!/usr/bin/env python3
"""Who calls into the guest's graphics bring-up?  (the last hop before the wall)

find-vd-callsites.py located the five Vd* call sites.  They sit in one tight guest
band, 0x829EE7B8 .. 0x829FD3B0 -- about 12 KB of recompiled guest code -- and
sub_829FD1D8 carries two of the five (VdInitializeEngines + VdSetGraphicsInterruptCallback),
so it is the guest's own graphics bring-up routine.

The runtime census shows none of the five was ever called, so the run stops BEFORE
entering that band.  The last hop is therefore whoever calls into it.  This finds the
callers of each of the five Vd*-carrying functions, plus indirect entry (the guest
reaches a function either by a direct `sub_XXXX(ctx, base)` call or through
REX_CALL_INDIRECT_FUNC, and only the first is greppable).

Two things are reported separately because they mean different things:
  DIRECT callers   - greppable, and the caller is identifiable
  INDIRECT entries - the function's address is only ever taken, so the real caller is
                     whatever the function-pointer table holds.  That is a different
                     investigation and is called out rather than hidden.

Positive control: sub_829FD1D8 must be found, and NtAllocateVirtualMemory-style direct
calls must be found at all -- if the direct-call form finds nothing, the form is wrong.

Usage: find-graphics-callers.py [path/to/generated/default]
"""
import re
import sys
from collections import defaultdict
from pathlib import Path

GEN = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(
    r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")

# The five functions that carry a Vd* call site, from find-vd-callsites.py.
GRAPHICS = {
    "829FD1D8": "carries VdInitializeEngines + VdSetGraphicsInterruptCallback",
    "829FD3B0": "carries VdSetGraphicsInterruptCallback",
    "829F27C0": "carries VdEnableDisableClockGating",
    "829FAAF0": "carries VdQueryVideoFlags",
    "829EE7B8": "carries VdInitializeRingBuffer",
}

FUNC = re.compile(r"^DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]+)\) \{", re.M)
RE_DIRECT = re.compile(r"^\s*(sub_[0-9A-Fa-f]+)\(ctx, base\);", re.M)
RE_ADDR = re.compile(r"ctx\.r\d+\.(?:u64|s64) = (?:\d+|sub_0x)?(sub_[0-9A-Fa-f]+)\.guest_address|"
                     r"reinterpret_cast[^(]*\((sub_[0-9A-Fa-f]+)")
# A guest address that merely names the function, e.g. mtctr of its entry.
RE_LIT = re.compile(r"\b(82[0-9A-F]{6})\b")

files = sorted(GEN.glob("pinyon_shift_recomp.*.cpp"))
entries = {}   # name -> (file, line, pos)
texts = {}
for f in files:
    txt = f.read_text(encoding="utf-8", errors="replace")
    texts[f] = txt
    for m in FUNC.finditer(txt):
        entries[m.group(1)] = (f, txt.count("\n", 0, m.start()) + 1, m.start())
print("=== %s ===" % GEN)
print("  %d files, %d DEFINE_REX_FUNC" % (len(files), len(entries)))
if not entries:
    print("  CONTROL FAILED: no functions parsed")
    raise SystemExit(1)
print("  CONTROL OK\n")

targets = ["sub_" + a for a in GRAPHICS]
missing = [t for t in targets if t not in entries]
if missing:
    print("  WARNING: not found in this tree: %s" % ", ".join(missing))
print()

callers = defaultdict(list)
indirect = defaultdict(list)
n_direct_total = 0
for f, txt in texts.items():
    funcs = [(m.start(), m.group(1)) for m in FUNC.finditer(txt)]
    for m in RE_DIRECT.finditer(txt):
        n_direct_total += 1
        callee = m.group(1)
        if callee not in targets:
            continue
        host = None
        for pos, nm in funcs:
            if pos <= m.start():
                host = nm
            else:
                break
        if host:
            callers[callee].append((host, f.name, txt.count("\n", 0, m.start()) + 1))

for f, txt in texts.items():
    funcs = [(m.start(), m.group(1)) for m in FUNC.finditer(txt)]
    for t in targets:
        addr = t[4:].upper()
        for m in RE_LIT.finditer(txt):
            if m.group(1) != addr:
                continue
            # skip the definition's own case labels
            host = None
            for pos, nm in funcs:
                if pos <= m.start():
                    host = nm
                else:
                    break
            if host and host != t:
                indirect[t].append((host, f.name, txt.count("\n", 0, m.start()) + 1))

print("=== direct callers (greppable) ===")
print("  direct call form found %d sites in total (form sanity: must be > 0)" % n_direct_total)
if n_direct_total == 0:
    print("  CONTROL FAILED: the direct-call form matched nothing, results are void")
    raise SystemExit(1)
for t in targets:
    tag = GRAPHICS.get(t[4:], "")
    cs = callers.get(t, [])
    print("  %-14s %d direct caller(s)   %s" % (t, len(cs), tag))
    for h, fn, line in cs[:10]:
        print("        %-16s %s:%d" % (h, fn, line))
    if not cs:
        print("        *** NO direct caller -- this function is reached only indirectly ***")

print()
print("=== guest addresses that merely NAME the function (candidate indirect entries) ===")
for t in targets:
    hs = indirect.get(t, [])
    uniq = sorted({h for h, _f, _l in hs})
    print("  %-14s named in %d site(s); distinct enclosing functions: %d" % (t, len(hs), len(uniq)))
    for h in uniq[:10]:
        print("        %s" % h)
