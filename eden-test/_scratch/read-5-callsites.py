#!/usr/bin/env python3
"""Dump the code around the five remaining candidate call sites of sub_824E2E48.

209 call sites collapse onto 4 owning functions.  One of them, sub_8250D260, holds
204 of them and passes XEX string literals -- and the probe never saw a single
0x82xxxxxx, so that one is not the live path.  That leaves five call sites in three
functions, which is small enough to read rather than instrument.

For each, print the instructions that set r4 (the argument that becomes the parser's
name pointer) in the ~25 lines before the call, so a literal address is obvious and a
computed one is obvious too.

Positive control: sub_8250D260 is printed as well, as the shape a KNOWN-literal call
site looks like.  If the control does not show `lis` + `addi` forming a 0x82xxxxxx
value, the reader is not reading the argument correctly and the other five mean
nothing.
"""
import re
from pathlib import Path

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
CALL = re.compile(r"sub_824E2E48\(ctx, base\);")

SITES = [
    ("sub_82BCE8D0  (control: known-literal shape)", "pinyon_shift_recomp.98.cpp", 3828, 20),
    ("sub_82BCE8D0  cand 1", "pinyon_shift_recomp.227.cpp", 24576, 22),
    ("sub_82BCE8D0  cand 2", "pinyon_shift_recomp.227.cpp", 24659, 22),
    ("sub_8284C1B8  cand 3", "pinyon_shift_recomp.71.cpp", 13189, 22),
    ("sub_8284C1B8  cand 4", "pinyon_shift_recomp.71.cpp", 13197, 22),
    ("sub_824F2698  cand 5", "pinyon_shift_recomp.43.cpp", 2767, 22),
]
u32 = lambda x: x & 0xFFFFFFFF

LIS = re.compile(r"ctx\.r(\d+)\.s64 = (-?\d+);")
ADDI = re.compile(r"ctx\.r(\d+)\.s64 = ctx\.r(\d+)\.s64 \+ (-?\d+);")
MR = re.compile(r"ctx\.r(\d+)\.u64 = ctx\.r(\d+)\.u64;")

for label, fname, line, back in SITES:
    path = GEN / fname
    if not path.exists():
        print("=== %s : %s MISSING ===" % (label, fname))
        continue
    lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
    print("=" * 78)
    print("=== %s   %s:%d ===" % (label, fname, line))
    print("=" * 78)
    reg = {}
    lo = max(0, line - 1 - back)
    for i in range(lo, min(len(lines), line + 2)):
        txt = lines[i]
        if "loc_" in txt and txt.strip().endswith(":"):
            reg = {}
        m = LIS.search(txt)
        if m:
            reg[m.group(1)] = u32(int(m.group(2)))
        m2 = ADDI.search(txt)
        if m2:
            d, s, imm = m2.group(1), m2.group(2), int(m2.group(3))
            if s in reg:
                reg[d] = u32(reg[s] + imm)
            else:
                reg.pop(d, None)
        m3 = MR.search(txt)
        if m3:
            d, s = m3.group(1), m3.group(2)
            if s in reg:
                reg[d] = reg[s]
            else:
                reg.pop(d, None)
        mark = "  <<< CALL" if CALL.search(txt) else ""
        extra = ""
        if i + 1 == line and "4" in reg:
            v = reg["4"]
            extra = "     [r4 = 0x%08X%s]" % (v, "  IN IMAGE" if 0x82000000 <= v < 0x83620000 else "")
        print("  %6d  %s%s%s" % (i + 1, txt.strip()[:78], extra, mark))
    print()
