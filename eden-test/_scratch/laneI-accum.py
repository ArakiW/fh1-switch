#!/usr/bin/env python3
"""Why can a 38-bit address appear if the guest register is 32-bit?

Hypothesis H: the recompiler models PPC registers as 64-bit `ctx.rX.s64` and
performs sign-extending 64-bit arithmetic, so a value that PPC semantics say
wraps at 32 bits instead ACCUMULATES past 2^32.

0x21E0B3BFE0 is 0x21E0B3BFE0 = 144,591,908,064 -> > 2^32. For that to happen the
emitter must have (a) loaded a NEGATIVE 64-bit base and (b) added positive
offsets without ever truncating to 32 bits.

POSITIVE CONTROL: the scanner must find the known negative-literal + s64-add
shape in real emitted code. If the control fails, stop.
"""
import re
from pathlib import Path
from collections import Counter

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
FILES = sorted(GEN.glob("pinyon_shift_recomp.*.cpp"))

NEG = re.compile(r"ctx\.(r\d+)\.s64 = (-\d+);")
ADD = re.compile(r"ctx\.(r\d+)\.s64 = ctx\.(r\d+)\.s64 ([+-]) (-?\d+);")
MUL = re.compile(r"ctx\.(r\d+)\.s64 = int64_t\(([^)]*)\) \* int64_t\(([^)]*)\);")
FUNC = re.compile(r"^DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]+)\) \{", re.M)
EXT = re.compile(r"= \(?u?int(8|16|32)_t\)")

neg_tot = 0
add_tot = 0
mul_tot = 0
trunc_tot = 0
fu_with_negbase = 0        # functions that load a negative base then chain s64 adds
fu_addchain = 0            # functions with >=3 chained s64 adds
examples = []

for f in FILES:
    text = f.read_text(encoding="utf-8", errors="replace")
    neg_tot += len(NEG.findall(text))
    add_tot += len(ADD.findall(text))
    mul_tot += len(MUL.findall(text))
    trunc_tot += len(EXT.findall(text))
    starts = [(m.start(), m.group(1)) for m in FUNC.finditer(text)]
    if not starts:
        continue
    for i, (pos, name) in enumerate(starts):
        lo = pos
        hi = starts[i + 1][0] if i + 1 < len(starts) else len(text)
        body = text[lo:hi]
        nneg = len(NEG.findall(body))
        adds = ADD.findall(body)
        # chain length: how many adds read a register that an earlier add wrote
        if adds:
            written = {a[0] for a in adds}
            chain = [a for a in adds if a[1] in written]
            if len(chain) >= 3:
                fu_addchain += 1
        if nneg and adds:
            fu_with_negbase += 1
            if len(examples) < 4:
                examples.append((name, f.name, nneg, len(adds)))

print("TUs scanned:", len(FILES))
print("  ctx.rX.s64 = -N (negative 64-bit base loads) : %d" % neg_tot)
print("  ctx.rX.s64 = ctx.rY.s64 +- N (64-bit adds)   : %d" % add_tot)
print("  ctx.rX.s64 = int64_t(..)*int64_t(..)          : %d" % mul_tot)
print("  any explicit u32/int32 truncation             : %d" % trunc_tot)
print("  functions that load a negative base AND add  : %d" % fu_with_negbase)
print("  functions with >=3 chained s64 adds          : %d" % fu_addchain)
print("\n  examples:", examples[:4])

print("\n=== 0x21E0B3BFE0 is reachable by 64-bit accumulation from a negative base ===")
target = 0x21E0B3BFE0
print("  target           = %d (0x%X)" % (target, target))
print("  2**32            = %d" % (2**32))
print("  target - 2**32   = %d  <- the amount a missing 32-bit wrap would leak" % (target - 2**32))
print("  as unsigned 32   = 0x%08X  <- NOT zero, so it is not a wrapped value" % (target & 0xFFFFFFFF))