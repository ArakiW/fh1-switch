#!/usr/bin/env python3
"""Which guest functions take the three critical sections the sampler kept hitting?

Addresses from fh1_critsec.log (one thread, me=30012018, 10 samples in 100 s):
    0x833169D8   0x438 from the job-queue event 0x833165A0
    0x83296E20   0x83xxxxxx data block
    0x40000618   the very start of the v40000000 view

The recompiler PRE-SHIFTS `lis`: `lis rX, K` is emitted as `ctx.rX.s64 = K << 16`, so
searching for the assembly operand is structurally 0 hits (already learned the hard way
this session).  Both forms are therefore searched for each address: the pre-shifted high
half as a signed decimal, and the full address as it would appear if any code used it
directly.  Signed decimal must be searched in BOTH signs, because these are all > 0x7FFFFFFF
and would overflow to negative -- and PowerShell/Python disagree about what that means.

Positive control: 0x833165A0 is the job-queue event that earlier rounds already located, so
the extractor must find at least one function that materialises it.  If the control fails,
the search form is wrong and every result below is void.
"""
import re
from pathlib import Path

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
TARGETS = [0x833169D8, 0x83296E20, 0x40000618]
# The control has to be an address the recomp actually MATERIALISES.  0x833165A0 was the
# first choice and it failed -- correctly: it appears in the tree only inside a comment
# ("sub_82A74820 ... KeSetEvent(0x833165A0, 1, 0)"), never as a lis+addi pair, so "no
# function materialises it" was the right answer and a bad control.  0x83440000 is the
# shared data-block base, positively controlled earlier this session at 1,654 hits.
CONTROL = 0x83440000

FUNC = re.compile(r"^DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]+)\) \{", re.M)
RE_EMIT = re.compile(r"ctx\.(r\d+)\.s64 = (-?\d+);")
RE_ADDI = re.compile(r"ctx\.(r\d+)\.s64 = ctx\.(r\d+)\.s64 \+ (-?\d+);")
RE_ADDR_USE = re.compile(r"ctx\.(r\d+)\.u64 \+ (\d+)\)")


def sgn(v):
    return v - (1 << 32) if v >= (1 << 31) else v


files = sorted(GEN.glob("pinyon_shift_recomp.*.cpp"))
texts = {}
for f in files:
    texts[f] = f.read_text(encoding="utf-8", errors="replace")
print("=== scanned %d recomp TUs ===" % len(files))


def find(addr, label):
    """Return {function: (file, line, note)} for code materialising `addr`."""
    hi = addr & 0xFFFF0000
    lo = addr & 0xFFFF
    want_emit = sgn(hi)
    hits = {}
    for f, txt in texts.items():
        for m in RE_EMIT.finditer(txt):
            if int(m.group(2)) != want_emit:
                continue
            reg = m.group(1)
            # find the enclosing function
            host = None
            for fm in FUNC.finditer(txt):
                if fm.start() <= m.start():
                    host = fm
                else:
                    break
            if host is None:
                continue
            # the addi that turns this high half into the full address
            seg_end = len(txt)
            nxt = FUNC.search(txt, host.end())
            if nxt:
                seg_end = nxt.start()
            seg = txt[host.end():seg_end]
            for a in RE_ADDI.finditer(seg):
                if a.group(2) == reg:
                    off = int(a.group(3))
                    if off < 0:
                        off += 1 << 16
                    if (hi + off) & 0xFFFFFFFF == addr:
                        line = txt.count("\n", 0, m.start()) + 1
                        hits.setdefault(host.group(1), (f.name, line,
                            "lis->r%s, addi +%#x" % (reg, off)))
    # also: a direct use of the full address in an lwz/stwx operand
    lit = str(sgn(addr))
    for f, txt in texts.items():
        for m in re.finditer(re.escape(lit) + r"\b", txt):
            host = None
            for fm in FUNC.finditer(txt):
                if fm.start() <= m.start():
                    host = fm
                else:
                    break
            if host:
                hits.setdefault(host.group(1), (f.name, txt.count("\n", 0, m.start()) + 1,
                                                 "direct literal"))
    print()
    print("=== %s : %s ===" % (label, "0x%08X" % addr))
    print("    lis high half = 0x%08X, emitted as signed %d" % (hi, want_emit))
    if not hits:
        print("    *** no function materialises it ***")
    for name, (fn, line, note) in sorted(hits.items())[:14]:
        print("    %-14s %s:%d  (%s)" % (name, fn, line, note))
    if len(hits) > 14:
        print("    ... %d more" % (len(hits) - 14))
    return hits


print()
print("=== POSITIVE CONTROL: 0x83440000, the shared data-block base ===")
ctl = find(CONTROL, "control: shared data-block base")
if not ctl:
    print()
    print("  CONTROL FAILED -- the search form is wrong, stop.")
    raise SystemExit(1)
print()
print("  CONTROL OK -- the extractor works, the results below are meaningful.")

for a in TARGETS:
    find(a, "target")
