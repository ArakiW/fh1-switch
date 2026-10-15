#!/usr/bin/env python3
"""Lane I: who writes the 38-bit addresses in the Eden Unmapped stream?

Key question, answered with POSITIVE CONTROLS:
  Is `ctx.rX.s64` a 64-bit field? If yes, a `lis`+`addi` chain in recompiled
  guest code CAN materialise an address > 2^32, and the briefing's premise
  ("a 32-bit PPC guest register CANNOT hold them") is WRONG.

  0x21E0B3BFE0 decomposes as: high half 0x21E0 = 8672.
  The 9 distinct fault offsets are a WALK of one object:
      +0x00 +0x08 +0x10 +0x20 +0x28 +0x30 +0x38 +0x40 +0x48
  which is a shape with 8-byte pointer members at +0x00..+0x48.

POSITIVE CONTROL 1: the generator must define s64 context fields.
POSITIVE CONTROL 2: `scan(8672<<16)` must be non-empty (the 0x21E0 base is real).
"""
import re, collections, sys
from pathlib import Path

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
FILES = sorted(GEN.glob("pinyon_shift_recomp.*.cpp"))
print("recompile TUs found:", len(FILES), [f.name for f in FILES][:4])
if not FILES:
    sys.exit("NO recompile TUs -- extractor untested, stop.")

text0 = FILES[0].read_text(encoding="utf-8", errors="replace")
print("TU0 size: %.2f MB" % (len(text0)/1e6))

# --- POSITIVE CONTROL 1: is there a 64-bit context field at all?
for pat in ("s64", "u64", "r3.s64"):
    print("  control: %-8s occurrences in TU0 = %d" % (pat, text0.count(pat)))

DECL = re.compile(r"struct\s+(\w*[Cc]ontext\w*)\s*\{")
decls = DECL.findall(text0)
print("  context struct declarations in TU0:", set(decls))

# find the member declarations inside the context struct
m = re.search(r"struct\s+Context\s*\{(.{0,4000})", text0, re.S)
if m:
    body = m.group(1)
    members = re.findall(r"(\w+)\s+(\w+)\s*;", body)
    print("  first 25 members of struct Context:")
    for t, n in members[:25]:
        print("      %-8s %s" % (t, n))
else:
    print("  struct Context not matched; listing any 's64' member decls")
    for mm in re.finditer(r"[\w:]+?\s+(\w+_s64)\s*;", text0):
        print("      ", mm.group(0))
        break

# --- The arithmetic the briefing says is impossible
addr = 0x21E0B3BFE0
print("\n=== ARITHMETIC ===")
print("  0x%X  bits=%d  >2^32? %s" % (addr, addr.bit_length(), addr > 0xFFFFFFFF))
print("  high half (addr>>16) = 0x%X = %d   <- the lis immediate" % (addr >> 16, addr >> 16))
print("  low  half (addr&0xFFFF) = 0x%X = %d" % (addr & 0xFFFF, addr & 0xFFFF))
print("  low16 as SIGNED s16 = %d  (a single addi range-checks only to +-32768)"
      % ((addr & 0xFFFF) - 0x10000 if (addr & 0xFFFF) >= 0x8000 else addr & 0xFFFF))
print("  NOTE: as a *64-bit* ctx field, lis 8672 -> 0x21E00000 is exact, and")
print("        subsequent s64 adds can carry past 0xFFFFFFFF with no wrap.")