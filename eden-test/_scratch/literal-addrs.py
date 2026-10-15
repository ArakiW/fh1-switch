#!/usr/bin/env python3
"""Resolve the 204 string-literal addresses sub_8250D260 passes to sub_824E2E48.

The shape in recomp.98.cpp is 204 near-identical blocks:

    addi r3, r1, 80            // out slot
    lis  r4/r11, -3225x        // link-time literal
    addi r4, r11/r4, <off>     //   + displacement
    bl   sub_824E2E48

so the pointer handed to the name resolver is a COMPILE-TIME CONSTANT in the XEX.
The probe measured those pointers as uncommitted, which cannot both be true and
consistent with the handle table at 0x83442E08 reading as committed.  So either the
literals sit outside the loaded image, or the pages they are on are not committed,
or the recovery mis-parsed `r11` vs `r4` (the blocks use a register that already
holds the `lis` result -- following only `addi r4, r11, ...` is not enough).

All three are checked here, by parsing the actual instruction text rather than by
assuming the shape.  Arithmetic is in Python: `lis` sign-extension has been
miscomputed by hand repeatedly in this project.

Positive control: the script must recover AT LEAST 200 literals and at least one
must land inside the XEX image span 0x82000000-0x83620000.  If the recovery finds
fewer, the parse is wrong and the addresses below mean nothing.
"""
import collections
import re
import struct
from pathlib import Path

SRC = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default"
           r"\pinyon_shift_recomp.98.cpp")
BASE = 0x82000000
IMAGE_END = 0x83620000
RUN = Path(r"E:\AI\FH1_SWITCH\eden-test\runs\hotglobal-20261006-065612")

u32 = lambda x: x & 0xFFFFFFFF

txt = SRC.read_text(encoding="utf-8", errors="replace")
lines = txt.splitlines()

# Walk the whole TU tracking the last `lis` seen for each register, and pick up any
# `addi rX, rY, imm` that feeds a call to sub_824E2E48 in r4.  Tracking is reset at
# every label, because a literal's `lis` and its `addi` are always adjacent here but
# the code should not depend on that.
reg = {}
literals = []
CALL = re.compile(r"sub_824E2E48\(ctx, base\);")
LIS = re.compile(r"ctx\.r(\d+)\.s64 = (-?\d+);")
ADDI = re.compile(r"ctx\.r(\d+)\.s64 = ctx\.r(\d+)\.s64 \+ (-?\d+);")
MR = re.compile(r"ctx\.r(\d+)\.u64 = ctx\.r(\d+)\.u64;")
LABEL = re.compile(r"^\s*loc_[0-9A-Fa-f]+:")

for i, ln in enumerate(lines):
    m = LABEL.match(ln)
    if m:
        reg = {}
    # A bare `ctx.rN.s64 = <number>;` IS the decompiled `lis` result -- the
    # `// lis r11,-32255` comment sits on the PREVIOUS line, so an earlier version
    # that guarded on `"lis " in ln` matched nothing and recovered 0 addresses.
    # The control caught it; the guard is simply wrong.
    # `lis rN,-32255` leaves -32255*65536 == -2113863680 in the recomp, and that
    # is the literal that appears in `ctx.rN.s64 = ...;`.  The value is ALREADY
    # shifted; shifting a second time annihilated the lis part and left the bare
    # displacement (0x00003B34 in one earlier run).  A bare
    # `ctx.rN.s64 = <number>;` is the decompiled lis result -- the `// lis` comment
    # sits on the PREVIOUS line, so guarding on `"lis " in ln` matches nothing.
    m = LIS.search(ln)
    if m:
        reg[m.group(1)] = u32(int(m.group(2)))
        continue
    m = ADDI.search(ln)
    if m:
        dst, src, imm = m.group(1), m.group(2), int(m.group(3))
        if src in reg:
            reg[dst] = u32(reg[src] + imm)
        else:
            reg.pop(dst, None)
        continue
    m = MR.search(ln)
    if m:
        dst, src = m.group(1), m.group(2)
        if src in reg:
            reg[dst] = reg[src]
        else:
            reg.pop(dst, None)
        continue
    if CALL.search(ln):
        if "4" in reg:
            literals.append((reg["4"], i + 1))

print("=== recovered string literals passed to sub_824E2E48 ===")
print("  recovered: %d" % len(literals))
if len(literals) < 200:
    print("  CONTROL FAILED: expected ~204; the parse is wrong and the addresses")
    print("  below mean nothing. Re-read the source before trusting them.")
    raise SystemExit(1)
print("  CONTROL OK (>= 200 recovered)")
print()

in_img = [a for a, _ in literals if BASE <= a < IMAGE_END]
print("  inside the XEX image 0x%08X..0x%08X : %d of %d"
      % (BASE, IMAGE_END, len(in_img), len(literals)))
print("  first 12 recovered addresses:")
for a, ln in literals[:12]:
    where = "in image" if BASE <= a < IMAGE_END else "OUTSIDE image"
    print("    %08X  (line %d)  %s" % (a, ln, where))
print()

# now check the committed set, taken from the run's own MMAN placements
backed = []
views = []
for f in sorted(RUN.glob("*.log")):
    for ln in f.read_text(encoding="utf-8", errors="replace").splitlines():
        m = re.search(r"MMAN view\[(\d+)\]\s+addr=0x([0-9A-Fa-f]+)\s+want=0x([0-9A-Fa-f]+).*NOT backed", ln)
        if m:
            views.append((int(m.group(1)), int(m.group(2), 16) - 0x100000000, int(m.group(3), 16)))
        m = re.search(r"MMAN (?:place|place-INSIDE)\s+addr=0x([0-9A-Fa-f]+)\s+want=0x([0-9A-Fa-f]+)\s+got=0x([0-9A-Fa-f]+)", ln)
        if m:
            a, w, g = int(m.group(1), 16), int(m.group(2), 16), int(m.group(3), 16)
            if g:
                backed.append((a - 0x100000000, a - 0x100000000 + g))

def backed_at(a):
    return any(lo <= a < hi for lo, hi in backed)

hit = [a for a, _ in literals if backed_at(a)]
print("=== vs the run's own backed ranges (base-relative) ===")
print("  literals inside a backed range : %d of %d" % (len(hit), len(literals)))
print()
if hit:
    print("  => the literals ARE backed, and the probe's 'uncommitted' reading for")
    print("     them contradicts the heap.  The probe's r3 capture is then the thing")
    print("     under suspicion, not the guest.")
else:
    print("  => the literals are NOT in any backed range.")
    print("     They are link-time constants in an image region the loader never")
    print("     backed, which would make EVERY name lookup fail by construction.")
    uniq = sorted({a for a, _ in literals})
    print("  distinct literals: %d, span 0x%08X..0x%08X"
          % (len(uniq), uniq[0], uniq[-1]))
    for a in uniq[:10]:
        v = next((i for i, (lo, w) in enumerate(views) if lo <= a < lo + w), None)
        print("    %08X  %s" % (a, ("view[%d]" % v) if v is not None else "outside all views"))
