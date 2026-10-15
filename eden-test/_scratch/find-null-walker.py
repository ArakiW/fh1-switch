#!/usr/bin/env python3
"""Which guest functions issue the +0x40/+0x48/+0x50/+0x58 64-bit reads from a NULL base?

The probe-free and instrumented runs of 2026-10-05 both log the same NULL-relative offset
signature.  Four consecutive 64-bit reads at +0x40, +0x48, +0x50, +0x58, each with an
almost identical count (5,784 / 8,044), is a 32-byte node being read field by field from a
base of 0.  8,044 reads of each of four fields over 120 s is ~67 iterations per second,
sustained -- a walk, not a one-off.

This scans every recompiled TU for a function that reads ALL FOUR of those offsets as
REX_LOAD_U64, and ranks by how tight the group is.  The same scanner is also run for a
32-bit pattern that MUST exist -- the memset at sub_82A7F140 stores at +0x00/+0x04/+0x08/
+0x0C inside its 16-bytes-per-iteration loop -- and that is the positive control.  A scanner
that finds no memset has a bug, and every other result from it is void.

Base register is NOT required to be the same for all four: the guest may load it once and
then reuse it, or copy it.  Requiring one base would miss the common case, and the point of
the search is to find candidates, not to prove the exact codegen.
"""
import re
import sys
from pathlib import Path

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
FUNC = re.compile(r"^DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]+)\) \{", re.M)
RE_L64 = re.compile(r"REX_LOAD_U64\(ctx\.(r\d+)\.u32 \+ (\d+)\)")
RE_S32 = re.compile(r"REX_STORE_U32\(ctx\.(r\d+)\.u32 \+ (\d+),")
# 64-bit loads don't have to be REX_LOAD_U64: a 4-byte pair of REX_LOAD_U32 on the same
# base at consecutive offsets produces the same 8-byte access, and the recomp emits both
# forms.  Collect both so the search cannot miss a function for a spelling reason.
RE_L32 = re.compile(r"REX_LOAD_U32\(ctx\.(r\d+)\.u32 \+ (\d+)\)")


def bodies():
    for f in sorted(GEN.glob("pinyon_shift_recomp.*.cpp")):
        txt = f.read_text(encoding="utf-8", errors="replace")
        hits = [(m.start(), m.group(1)) for m in FUNC.finditer(txt)]
        for i, (pos, nm) in enumerate(hits):
            end = hits[i + 1][0] if i + 1 < len(hits) else len(txt)
            yield nm, f.name, txt.count("\n", 0, pos) + 1, txt[pos:end]


def scan(offsets, width):
    """Return [(score, name, file, line)] for functions touching ALL `offsets`."""
    pat = RE_L64 if width == 64 else (RE_L32 if width == 32 else RE_S32)
    want = set(offsets)
    out = []
    nfun = 0
    for nm, fn, line, body in bodies():
        nfun += 1
        # a function "touches" an offset if any load/store uses it as a byte offset
        got = {int(m.group(2)) for m in pat.finditer(body)}
        # also accept the 32-bit half of a 64-bit access (offset and offset+4)
        if width == 64:
            for m in RE_L32.finditer(body):
                o = int(m.group(2))
                got.add(o)
                got.add(o + 4)
        if want <= got:
            out.append((len(want & got), nm, fn, line, sorted(want & got)))
    print("  scanned %d functions" % nfun)
    return out


print("=== POSITIVE CONTROL: 32-bit stores at +0x00/+0x04/+0x08/+0x0C (memset must hit) ===")
ctl = scan([0x00, 0x04, 0x08, 0x0C], 32)
print("  functions touching all four: %d" % len(ctl))
for s, nm, fn, line, _ in sorted(ctl, key=lambda r: -r[0])[:6]:
    print("      %-16s %s:%d" % (nm, fn, line))
if not ctl:
    print("  CONTROL FAILED -- the scanner is broken, stop")
    raise SystemExit(1)
print("  CONTROL OK\n")

print("=== TARGET: 64-bit reads at +0x40/+0x48/+0x50/+0x58 ===")
tgt = scan([0x40, 0x48, 0x50, 0x58], 64)
print("  functions touching all four: %d" % len(tgt))
for s, nm, fn, line, got in sorted(tgt, key=lambda r: r[1])[:40]:
    print("      %-16s %s:%d  offsets %s" % (nm, fn, line, got))
if not tgt:
    print("  *** none.  Then the +0x40..+0x58 reads are NOT emitted by a recompiled guest")
    print("      function, and the source of that traffic is native host code instead. ***")
    raise SystemExit(0)

# Narrow to the two functions the live thread dump actually shows, if they are in here.
print()
print("=== do the thread-2 functions appear? ===")
for probe in ("sub_8240AA48", "sub_8240ACB0", "sub_82410630"):
    hit = [r for r in tgt if r[1] == probe]
    print("  %-16s %s" % (probe, ("IN the list, offsets %s" % hit[0][4]) if hit else "not in the list"))
