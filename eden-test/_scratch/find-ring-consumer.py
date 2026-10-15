#!/usr/bin/env python3
"""Find the consumer of the 512-slot ring that sub_82C010A0 writes into.

sub_82C010A0 builds three addresses out of one `lis` immediate:

    lis  r11,-31932
    addi r31,r11,-26340     -> the critical-section object
    addi r10,r11,-26284     -> the ring COUNT   (compared against 512)
    addi r7, r11,-26240     -> the ring BASE    (indexed as count*8)

PPC `lis` sign-extends, so r11 = simm * 65536 as a signed 32-bit value; an address of
the form 0x833xxxxx therefore does not survive naive hex arithmetic, which is why
this is computed rather than done by hand.

The consumer has to touch the same COUNT and BASE, so the pair (count address, base
address) is a fingerprint.  This walks the generated C++ for every `lis`+`addi`
pair, computes the addresses, and reports every function that builds the same count
address as sub_82C010A0 -- i.e. every candidate reader of that ring.
"""
import re
import sys
from collections import defaultdict
from pathlib import Path

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
TARGET_COUNT = None   # filled from sub_82C010A0's own immediates
TARGET_BASE = None

lis_re = re.compile(r"ctx\.(r\d+)\.s64 = (-?\d+);")
addi_re = re.compile(r"ctx\.(r\d+)\.s64 = ctx\.(r\d+)\.s64 \+ (-?\d+);")
defn_re = re.compile(r"DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]+)\)")


def s32(v):
    return v - (1 << 32) if v >= (1 << 31) else v


def scan(path):
    """Yield (func, [(dst_reg, addr), ...]) for every lis+addi pair in the file."""
    fn = None
    lis = {}
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        m = defn_re.search(line)
        if m:
            fn = m.group(1)
            continue
        m = lis_re.search(line)
        if m:
            lis[m.group(1)] = s32(int(m.group(2)))
            continue
        m = addi_re.search(line)
        if m and m.group(2) in lis:
            dst, base_r, off = m.group(1), m.group(2), int(m.group(3))
            yield fn, m and dst, (lis[base_r] + off) & 0xFFFFFFFF


files = sorted(GEN.glob("pinyon_shift_recomp.*.cpp"))
print("scanning %d recomp TUs" % len(files))

# 1. learn the ring's addresses from sub_82C010A0 itself
src = (GEN / "pinyon_shift_recomp.84.cpp").read_text(encoding="utf-8", errors="replace")
i = src.find("DEFINE_REX_FUNC(sub_82C010A0)")
j = src.find("DEFINE_REX_FUNC(", i + 10)
body = src[i:j]
lis = {}
count_a = base_a = None
for line in body.splitlines():
    m = lis_re.search(line)
    if m:
        lis[m.group(1)] = s32(int(m.group(2)))
    m = addi_re.search(line)
    if m and m.group(2) in lis:
        a = (lis[m.group(2)] + int(m.group(3))) & 0xFFFFFFFF
        if m.group(1) == "r10":
            count_a = a
        if m.group(1) == "r7":
            base_a = a
print("sub_82C010A0  ring COUNT @ %08X   ring BASE @ %08X" % (count_a, base_a))
if count_a is None or base_a is None:
    print("  could not recover both addresses from the source -- aborting")
    sys.exit(1)

# 2. every other function that builds the same count address
by_addr = defaultdict(set)
for p in files:
    fn = None
    for line in p.read_text(encoding="utf-8", errors="replace").splitlines():
        m = defn_re.search(line)
        if m:
            fn = m.group(1)
            lis = {}
            continue
        m = lis_re.search(line)
        if m:
            lis[m.group(1)] = s32(int(m.group(2)))
            continue
        m = addi_re.search(line)
        if m and m.group(2) in lis and fn:
            by_addr[(lis[m.group(2)] + int(m.group(3))) & 0xFFFFFFFF].add(fn)

print()
print("functions that compute the ring COUNT address %08X:" % count_a)
for fn in sorted(by_addr.get(count_a, ())):
    print("   %s" % fn)
print()
print("functions that compute the ring BASE address %08X:" % base_a)
for fn in sorted(by_addr.get(base_a, ())):
    print("   %s" % fn)
print()
print("sanity: how many functions compute each address at all (is the pair rare?)")
print("   %08X used by %d functions" % (count_a, len(by_addr.get(count_a, ()))))
print("   %08X used by %d functions" % (base_a, len(by_addr.get(base_a, ()))))
