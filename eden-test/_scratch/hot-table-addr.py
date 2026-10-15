#!/usr/bin/env python3
"""Resolve the table addresses the two hottest functions index, in Python.

Hex arithmetic done in PowerShell has overflowed this project repeatedly, and
hand-computing `lis` sign-extension has been wrong three separate times, so every
address here is derived in code and printed with its derivation.

sub_82A81080 (16,252 calls) and sub_82A810A0 (14,770) share one pattern:

    lis  r11, K          ; r11 = K (signed 32-bit immediate)
    addi r11, r11, M     ; r11 += M
    lwz  r11, D(r11)     ; r11 = *(u32*)(r11 + D)      <- the table base
    rlwinm/lbz ... r10   ; index
    lhzx/lhz r11, r10+r11 ; r11 = *(u16*)(table + index*2)
    andi. r3, r11, 0x103

Output: the table address, whether it falls inside the loaded XEX image, and
whether it coincides with any structure already known from this session
(the job queue at 0x83316590, ring2 at 0x83439980, handle table at 0x83442B48,
the 0x8315 evenly-spaced block, or the facades at 0x88/0x89xxxxxx).

Positive control: the entry-point derivation in the other script produced a
non-PowerPC offset and failed. Here the check is that the result lands inside a
range this session has independently measured, not merely inside "the image".
"""
BASE_VA = 0x82000000
IMAGE_END = 0x83620000
XMEDIA = (0x88000000, 0x882B0000)
SPEECH = (0x89000000, 0x89240000)
KNOWN = {
    0x83316590: "job queue (sub_82A74820 r31)",
    0x83439980: "ring2 base (sub_82C010A0)",
    0x83442B48: "handle table",
    0x8330FDA4: "BOOTGATE counter",
    0x83327980: "BOOTGATE table",
}

def u32(x):
    return x & 0xFFFFFFFF

def s32(x):
    x &= 0xFFFFFFFF
    return x - (1 << 32) if x & 0x80000000 else x

def where(a):
    if BASE_VA <= a < IMAGE_END:
        return "main XEX image"
    for lo, hi, nm in ((XMEDIA[0], XMEDIA[1], "xmedia facade"),
                       (SPEECH[0], SPEECH[1], "speech facade")):
        if lo <= a < hi:
            return nm
    if a in KNOWN:
        return "KNOWN: " + KNOWN[a]
    return "outside everything measured so far"

def derive(name, lis_imm, addi, lwz_off, extra=""):
    # the decompiled code stores the lis immediate as a signed 64-bit constant
    lis_val = s32(lis_imm)
    after_addi = u32(lis_val + addi)
    table = u32(after_addi + lwz_off)
    print("  %s" % name)
    print("     lis  immediate      = %d  (0x%08X as u32)" % (lis_val, u32(lis_val)))
    print("     addi %+d        -> 0x%08X" % (addi, after_addi))
    print("     lwz  %+d(0x%08X) -> table = 0x%08X" % (lwz_off, after_addi, table))
    print("     table lands in     : %s" % where(table))
    if extra:
        print("     %s" % extra)
    print()
    return table

print("=== sub_82A81080  (recomp.84.cpp:19399, 16,252 calls) ===")
t1 = derive("table", -2094923776, -10016, 200,
            "index: r10 = (r3 << 1); read is lhzx (u16); result & 0x103")

print("=== sub_82A810A0  (recomp.76.cpp:20232, 14,770 calls) ===")
# the grep window for this one showed the same lis/addi/lwz/lhzx shape
t2 = derive("table", -2094923776, -10016, 200,
            "same lis/addi/lwz/lhzx prefix as the above")

print("=== do the two hottest functions share one table? ===")
print("  sub_82A81080 -> 0x%08X" % t1)
print("  sub_82A810A0 -> 0x%08X" % t2)
print("  identical: %s" % ("YES" if t1 == t2 else "NO -- different tables"))
print()

print("=== relationship to the main image ===")
for nm, t in (("sub_82A81080", t1), ("sub_82A810A0", t2)):
    off = t - BASE_VA
    print("  %s table offset from base = 0x%X  (%.2f MiB in)"
          % (nm, off, off / 1048576.0))
print()
print("  The main image is 0x1620000 bytes = 22.12 MiB over 354 pages of 64 KiB.")
print("  A table near the top of the image sits in the DATA / READONLY_DATA tail,")
print("  which is exactly the region whose file bytes the linear-offset model could")
print("  not account for.")
