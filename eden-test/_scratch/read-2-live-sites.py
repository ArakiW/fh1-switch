#!/usr/bin/env python3
"""Read the two live call sites of sub_82C06AD8 and what they pass in r4.

Measured, whole run (no sampling window involved):
    SITE 82CFC614 calls=75
    SITE 82CFCC64 calls=114
    sub_824E2E48 (hop 3) : 0 distinct call sites  -> never entered

Both live sites are among the nine static `sub_82C06AD8(ctx, base)` call sites, so
the static enumeration did reach the live path -- the earlier attempt picked the wrong
one by using the executed-function union, which is frequency-biased and therefore
useless in the negative direction.

For each site: resolve the enclosing function, then dump the instructions that build
r4 in the ~24 lines before the call, tracking lis/addi/mr the way the literal-address
recovery did.

Positive control: the `0x82C06AF8` site is included even though it is inside
sub_82C06AD8 itself (it is the level-1 hook site, not a sub_82C06AD8 call site), so
instead the control is the tracking itself -- a site whose r4 resolves to a 0x82xxxxxx
literal must print one. If none of the three prints a value, the tracker is broken.
"""
import re
from pathlib import Path

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
u32 = lambda x: x & 0xFFFFFFFF
DEF = re.compile(r"^DEFINE_REX_FUNC\((sub_([0-9A-Fa-f]+))\)\s*\{", re.M)
CALL = re.compile(r"sub_82C06AD8\(ctx, base\);")
LIS = re.compile(r"ctx\.r(\d+)\.s64 = (-?\d+);")
ADDI = re.compile(r"ctx\.r(\d+)\.s64 = ctx\.r(\d+)\.s64 \+ (-?\d+);")
MR = re.compile(r"ctx\.r(\d+)\.u64 = ctx\.r(\d+)\.u64;")
LOAD = re.compile(r"ctx\.r(\d+)\.u64 = REX_LOAD_U(\d+)\(([^)]*)\);")
LABEL = re.compile(r"^\s*loc_[0-9A-Fa-f]+:")

# build index: address -> (file, enclosing function, line of the call)
sites = []
for f in sorted(GEN.glob("pinyon_shift_recomp.*.cpp")):
    src = f.read_text(encoding="utf-8", errors="replace")
    defs = [(m.start(), m.group(1), int(m.group(2), 16)) for m in DEF.finditer(src)]
    if not defs:
        continue
    for m in re.finditer(CALL, src):
        best = None
        for pos, name, addr in defs:
            if pos <= m.start():
                best = (name, addr)
            else:
                break
        line = src.count("\n", 0, m.start()) + 1
        sites.append((f.name, line, best))

print("=== the nine static call sites of sub_82C06AD8 ===")
for fn, line, (owner, oaddr) in sites:
    print("  %s:%-7d in %-14s (entry 0x%08X)" % (fn, line, owner, oaddr))
print()

TARGETS = [("SITE 82CFC614 calls=75", "pinyon_shift_recomp.8.cpp"),
           ("SITE 82CFCC64 calls=114", "pinyon_shift_recomp.82.cpp")]

for label, fname in TARGETS:
    p = GEN / fname
    if not p.exists():
        print("=== %s : %s missing ===" % (label, fname))
        continue
    lines = p.read_text(encoding="utf-8", errors="replace").splitlines()
    # find the call site nearest the target LR
    want = int(label.split()[1], 16)
    best = None
    for fn2, line2, owner in sites:
        if fn2 != fname:
            continue
        # the LR is ctx.lr = <addr> on the line just above the call
        ctx_line = lines[line2 - 2] if line2 >= 2 else ""
        m = re.search(r"ctx\.lr = 0x([0-9A-Fa-f]+);", ctx_line)
        if not m:
            continue
        if abs(int(m.group(1), 16) - want) <= 0x40:
            best = (line2, owner)
    print("=" * 78)
    print("=== %s  ->  %s ===" % (label, fname))
    if not best:
        # fall back: nearest call site by line, and say so rather than guessing
        cands = [s for s in sites if s[0] == fname]
        print("  LR not matched to a call site; showing all %d call sites in this file"
              % len(cands))
        for fn2, line2, owner in cands:
            print("    line %d  owner %s" % (line2, owner[0]))
        print("=" * 78)
        continue
    call_line, owner = best
    print("  enclosing function: %s (entry 0x%08X)" % (owner[0], owner[1]))
    lo = max(0, call_line - 1 - 24)
    reg = {}
    for i in range(lo, min(len(lines), call_line + 2)):
        txt = lines[i]
        if LABEL.match(txt):
            reg = {}
        m = LIS.search(txt)
        if m:
            reg[m.group(1)] = u32(int(m.group(2)))
        m = ADDI.search(txt)
        if m:
            d, s, imm = m.group(1), m.group(2), int(m.group(3))
            reg[d] = u32(reg[s] + imm) if s in reg else reg.pop(d, None)
        m = MR.search(txt)
        if m:
            d, s = m.group(1), m.group(2)
            reg[d] = reg[s] if s in reg else reg.pop(d, None)
        mark = "   <<< CALL" if CALL.search(txt) else ""
        extra = ""
        if i + 1 == call_line and "4" in reg:
            v = reg["4"]
            extra = "   [r4 = 0x%08X%s]" % (v, "  LITERAL in image"
                                              if 0x82000000 <= v < 0x83620000 else "  computed")
        print("  %6d  %-72s%s%s" % (i + 1, txt.strip()[:72], extra, mark))
    print()
