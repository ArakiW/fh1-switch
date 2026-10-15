#!/usr/bin/env python3
"""Who supplies the `obj` pointer to the two live callers of sub_82C06AD8?

Measured chain so far (whole-run counters, no sampling window anywhere in it):
    sub_82CFC530   <- site 0x82C06AF8  (inside sub_82C06AD8)
    sub_82C06AD8   <- site 0x82CFC614 calls=75  (inside sub_82CFC5E0)
                     site 0x82CFCC64  calls=114 (inside sub_82CFCC28)
    sub_824E2E48   <- 0 call sites; never entered, so it is NOT in the chain

Both live callers pass their OWN first argument straight through (`mr r4,r3`), so
`obj` is the object pointer those two functions received.  This enumerates their call
sites and, for each, whether the object pointer is a literal, a load from a struct, or
something computed -- because the answer differs per shape and only the literal case
is instantly checkable against the backed set.

Reported per site: enclosing function, the tracked r3, and how r3 got there.
A site whose r3 cannot be resolved is reported as UNRESOLVED rather than skipped.
"""
import re
from pathlib import Path

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
u32 = lambda x: x & 0xFFFFFFFF
DEF = re.compile(r"^DEFINE_REX_FUNC\((sub_([0-9A-Fa-f]+))\)\s*\{", re.M)
LIS = re.compile(r"ctx\.r(\d+)\.s64 = (-?\d+);")
ADDI = re.compile(r"ctx\.r(\d+)\.s64 = ctx\.r(\d+)\.s64 \+ (-?\d+);")
MR = re.compile(r"ctx\.r(\d+)\.u64 = ctx\.r(\d+)\.u64;")
LOAD = re.compile(r"ctx\.r(\d+)\.u64 = REX_LOAD_U\d+\((ctx\.r\d+\.u32 \+ -?\d+)\);")
LABEL = re.compile(r"^\s*loc_[0-9A-Fa-f]+:")
IN_IMG = (0x82000000, 0x83620000)

TARGETS = ["sub_82CFC5E0", "sub_82CFCC28"]

for target in TARGETS:
    callre = re.compile(re.escape(target) + r"\(ctx, base\);")
    print("=" * 78)
    print("=== call sites of %s ===" % target)
    total = 0
    shapes = {"literal": 0, "load": 0, "register": 0, "unresolved": 0}
    for f in sorted(GEN.glob("pinyon_shift_recomp.*.cpp")):
        src = f.read_text(encoding="utf-8", errors="replace")
        defs = [(m.start(), m.group(1), int(m.group(2), 16)) for m in DEF.finditer(src)]
        if not defs:
            continue
        lines = src.splitlines()
        for m in re.finditer(callre, src):
            total += 1
            best = None
            for pos, name, addr in defs:
                if pos <= m.start():
                    best = (name, addr)
                else:
                    break
            line_no = src.count("\n", 0, m.start()) + 1
            lo = max(0, line_no - 1 - 20)
            reg = {}
            how = "unresolved"
            val = None
            for i in range(lo, line_no + 1):
                txt = lines[i]
                if LABEL.match(txt):
                    reg = {}
                mm = LIS.search(txt)
                if mm:
                    reg[mm.group(1)] = u32(int(mm.group(2)))
                mm = ADDI.search(txt)
                if mm:
                    d, s, imm = mm.group(1), mm.group(2), int(mm.group(3))
                    reg[d] = u32(reg[s] + imm) if s in reg else reg.pop(d, None)
                mm = MR.search(txt)
                if mm:
                    d, s = mm.group(1), mm.group(2)
                    if s in reg:
                        reg[d] = reg[s]
                        how = "literal" if IN_IMG[0] <= reg[d] < IN_IMG[1] else "computed"
                        val = reg[d]
                    else:
                        reg.pop(d, None)
                mm = LOAD.search(txt)
                if mm:
                    reg.pop(mm.group(1), None)
            if "3" in reg and val is None:
                val = reg["3"]
                how = "literal" if IN_IMG[0] <= val < IN_IMG[1] else "computed"
            shapes[how] = shapes.get(how, 0) + 1
            print("  %s:%-7d in %-14s  r3=%s  [%s]"
                  % (f.name, line_no, best[0] if best else "?",
                     ("0x%08X" % val) if val is not None else "unresolved", how))
    print("  --- %d call sites; shapes: %s" % (total, shapes))
    print()
