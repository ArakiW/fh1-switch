#!/usr/bin/env python3
"""Are the 33 addresses STRPROBE saw compile-time constants of the 65 call sites?

sub_82CFC530 is called from 65 sites.  The one site read by hand passes
`lis r11,-32253 ; addi r31,r11,8172` -- a CONSTANT guest address, 0x82031FFC, which
is inside the loaded image.  The 33 addresses the probe captured are mostly NOT inside
the image (0x6B02xxxx, 0xB820xxxx, 0x5AC0xxxx, ...) and they differ between runs.

Those two facts are only compatible in one of two ways, and the difference matters:
  (a) every one of the 33 is a call-site constant  -> the guest is calling its
      initialiser on addresses outside its own image, which is a loader/placement
      question, not a heap question;
  (b) some of them match no call site            -> they are data-driven, i.e. the
      guest is dereferencing a pointer it computed, and the heap question stands.

So: walk back from each call site through the `mr r3,rN` / `addi rN,rM,imm` /
`lis rM,imm` pattern and collect the constant each site passes.  Arithmetic is done
with explicit 32-bit wraparound -- `lis` sign-extension has been miscomputed by hand
in this project before.

Positive control: the one site already read by hand must appear with 0x82031FFC.  If
it does not, the walk-back is wrong and nothing below can be trusted.
"""
import collections
import re
from pathlib import Path

GEN = Path(r"E:\AI\FH1_WITCHX")  # placeholder, replaced below
GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
CC = Path(r"E:\AI\FH1_SWITCH\eden-test\runs\hotglobal-20261006-024124\fh1_call_census.log")

u32 = lambda x: x & 0xFFFFFFFF


def lis_value(imm):
    """`lis rD, imm` -> the 32-bit value the recomp stores in rD."""
    return u32(imm)


# --- 1. the addresses the probe saw ----------------------------------------
seen = collections.Counter()
for ln in CC.read_text(encoding="utf-8", errors="replace").splitlines():
    m = re.match(r"\s*STR\[\d+\]\s+([0-9A-Fa-f]{8}):", ln)
    if m:
        seen[int(m.group(1), 16)] += 1
print("=== addresses STRPROBE captured: %d distinct, %d rows ==="
      % (len(seen), sum(seen.values())))
print()

# --- 2. walk back from every call site ------------------------------------
# The recomp emits, immediately before the call:
#     ctx.lr = 0x<site+0x40>;
#     sub_82CFC530(ctx, base);
# and before that an `mr r3,rN`.  We track `lis rM,imm` / `addi rN,rM,imm` /
# `mr rD,rN` within a small window above each call.
LIS = re.compile(r"ctx\.r(\d+)\.s64 = (-?\d+);")
ADDI = re.compile(r"ctx\.r(\d+)\.s64 = ctx\.r(\d+)\.s64 \+ (-?\d+);")
MR = re.compile(r"ctx\.r(\d+)\.u64 = ctx\.r(\d+)\.u64;")
CALL = re.compile(r"sub_82CFC530\(ctx, base\);")

site_const = {}
n_sites = 0
n_unresolved = 0
for f in sorted(GEN.glob("pinyon_shift_recomp.*.cpp")):
    lines = f.read_text(encoding="utf-8", errors="replace").splitlines()
    for i, ln in enumerate(lines):
        if not CALL.search(ln):
            continue
        n_sites += 1
        reg = {}          # register -> known constant, within the window
        val = None
        for j in range(max(0, i - 40), i):
            t = lines[j]
            m = LIS.search(t)
            if m:
                reg[m.group(1)] = lis_value(int(m.group(2)))
                continue
            m = ADDI.search(t)
            if m:
                dst, src, imm = m.group(1), m.group(2), int(m.group(3))
                if src in reg:
                    reg[dst] = u32(reg[src] + imm)
                else:
                    reg.pop(dst, None)
                continue
            m = MR.search(t)
            if m:
                dst, src = m.group(1), m.group(2)
                if src in reg:
                    reg[dst] = reg[src]
                else:
                    reg.pop(dst, None)
                continue
            # r3 is read out of the map after the loop, not here: the MR branch
            # above `continue`s, so a `mr r3,rN` line never reached a second
            # pattern and val stayed None for every site.
        val = reg.get("3")
        if val is None:
            n_unresolved += 1
        else:
            site_const.setdefault(val, []).append("%s:%d" % (f.name, i + 1))

print("=== call sites of sub_82CFC530 ===")
print("  total call sites          : %d" % n_sites)
print("  resolved to a constant    : %d" % (n_sites - n_unresolved))
print("  NOT resolved by the walk  : %d" % n_unresolved)
print("  distinct constants        : %d" % len(site_const))
print()

# --- 3. positive control ---------------------------------------------------
CTRL = 0x82031FFC
print("=== positive control: the site read by hand ===")
if CTRL in site_const:
    print("  OK   0x%08X found at %s" % (CTRL, ", ".join(site_const[CTRL][:3])))
else:
    print("  CONTROL FAILED: 0x%08X not among the walked constants." % CTRL)
    print("  The walk-back is wrong; the comparison below is void.")
    raise SystemExit(1)
print()

# --- 4. the comparison -----------------------------------------------------
print("=== do the probe's addresses match call-site constants? ===")
matched = [a for a in seen if a in site_const]
unmatched = [a for a in seen if a not in site_const]
print("  matched to a call site : %d of %d distinct" % (len(matched), len(seen)))
print("  NOT matched            : %d of %d distinct" % (len(unmatched), len(seen)))
print()
if unmatched:
    print("  addresses with no call-site constant (these are data-driven):")
    for a in sorted(unmatched, key=lambda x: -seen[x])[:20]:
        print("    %08X  x%-4d" % (a, seen[a]))
print()
print("=== the matched ones ===")
for a in sorted(matched, key=lambda x: -seen[x])[:20]:
    inimg = 0x82000000 <= a < 0x83620000
    print("    %08X  x%-4d  %-28s %s" % (a, seen[a], ", ".join(site_const[a][:2]),
                                        "in image" if inimg else "OUTSIDE image"))
