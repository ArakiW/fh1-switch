#!/usr/bin/env python3
"""Close the loop: is the record table backed, and the name not?

sub_82C074E8 loads a POINTER out of a fixed XEX global:

    lis    r10, -31932          ; a constant in 0x83xxxxxx -- the XEX data section
    lis    r11, -31932
    addi   r31, r11, 11080
    lwz    r11, 11784(r10)      ; the pointer lives here
    clrlwi r9, r11, 31          ; one-shot init guard on bit 0

That pointer becomes r28 in sub_82C06AD8, and the record is addressed as
    (result >> 28) * 28 + r28 + 256
so if the table is backed and the NAME is not, the chain is: parse an unbacked name
-> hash -> index a backed table -> get a 16-bit id.  The defect would then be
entirely upstream of the table, which is a different fix from backing more memory.

All arithmetic in Python: `lis` sign-extension has been miscomputed by hand here
before, and PowerShell overflowed on these addresses earlier in the same session.
"""
import re
from pathlib import Path

RUN = Path(r"E:\AI\FH1_SWITCH\eden-test\runs\hotglobal-20261006-033429")
BASE = 0x100000000
u32 = lambda x: x & 0xFFFFFFFF

LIS = -31932
lis_val = u32(LIS << 16)
g_ptr_slot = u32(lis_val + 11784)
r31_val = u32(lis_val + 11080)
image_lo, image_hi = 0x82000000, 0x83620000

print("=== sub_82C074E8's constants ===")
print("  lis r10/-31932      = 0x%08X" % lis_val)
print("  pointer slot        = 0x%08X   (lwz r11,11784(r10))" % g_ptr_slot)
print("  r31 (alt)           = 0x%08X   (addi r31,r11,11080)" % r31_val)
print("  inside XEX image    : %s" % ("YES" if image_lo <= lis_val < image_hi else "NO"))
print()

# --- the backed set, from the run's own log --------------------------------
#
# CORRECTION: the first version of this script filtered the placement lines to
# `addr < 4 GiB`, on the theory that anything above 4 GiB was a host address and not
# a guest VA.  That is wrong here: `MMAN place addr=0x182000000` is
# virtual_membase_ + 0x82000000, i.e. the XEX IMAGE placement written in the same
# base-relative form the views use.  Filtering it out deleted the entire XEX image
# from the backed set, which would have made every address look unbacked.  Both forms
# are base-relative, so every placement is a guest range and none is filtered out.
backed = []
views = []
for f in sorted(RUN.glob("*.log")):
    for ln in f.read_text(encoding="utf-8", errors="replace").splitlines():
        m = re.search(r"MMAN view\[(\d+)\]\s+addr=0x([0-9A-Fa-f]+)\s+want=0x([0-9A-Fa-f]+).*NOT backed", ln)
        if m:
            views.append((int(m.group(1)), int(m.group(2), 16) - BASE, int(m.group(3), 16)))
        m = re.search(r"MMAN (?:place|place-INSIDE)\s+addr=0x([0-9A-Fa-f]+)\s+want=0x([0-9A-Fa-f]+)\s+got=0x([0-9A-Fa-f]+)", ln)
        if m:
            a, w, g = int(m.group(1), 16), int(m.group(2), 16), int(m.group(3), 16)
            if g:
                lo, hi = a - BASE, a - BASE + g
                backed.append((lo, hi))


def backed_at(a):
    for lo, hi in backed:
        if lo <= a < hi:
            return (lo, hi)
    return None


def view_of(a):
    for i, lo, want in views:
        if lo <= a < lo + want:
            return i
    return None


print("=== are the table's own addresses backed? ===")
for nm, a in (("lis constant", lis_val), ("pointer slot", g_ptr_slot), ("r31 alt", r31_val)):
    b = backed_at(a)
    v = view_of(a)
    print("  %-13s 0x%08X  backed=%-5s  view=%s"
          % (nm, a, "YES" if b else "NO", ("view[%d]" % v) if v is not None else "outside"))
print()

# --- and the names, for contrast --------------------------------------------
addrs = set()
for ln in (RUN / "fh1_call_census.log").read_text(encoding="utf-8", errors="replace").splitlines():
    m = re.match(r"\s*STR\[\d+\]\s+([0-9A-Fa-f]{8}):", ln)
    if m:
        addrs.add(int(m.group(1), 16))
print("=== contrast: the %d name addresses ===" % len(addrs))
nb = sum(1 for a in addrs if backed_at(a))
nv = sum(1 for a in addrs if view_of(a) is not None)
print("  backed           : %d" % nb)
print("  not backed       : %d" % (len(addrs) - nb))
print("  inside a view    : %d" % nv)
print()
print("=== the verdict this establishes ===")
tbl_ok = backed_at(lis_val) is not None
name_ok = nb
if tbl_ok:
    print("  The record table's own global (0x%08X) IS backed." % lis_val)
    # COMPUTED, not hardcoded.  A previous revision of this file printed
    # "0 of %d backed" as a literal, which did not follow the fix above that
    # stopped excluding the base-relative XEX-image placement from the backed set.
    # The real number is 11 of 165 -- those 11 are the built-in positive control:
    # the probe can see backed pages, so "unbacked" is a property of the address and
    # not of the instrument.
    print("  The names: %d of %d are backed, %d are not (%d are inside a recorded"
          " view)." % (name_ok, len(addrs), len(addrs) - name_ok, nv))
    print()
    print("  => the table side is fine.  The chain is:")
    print("       parse a name (mostly unbacked) -> hash it -> index a BACKED table")
    print("     Backing more memory would not change the first step: those pointers")
    print("     were never allocated by anyone.  The defect is upstream of the")
    print("     memory manager, which is why raising REX_GUEST_ARENA_BUDGET is the")
    print("     wrong fix.")
else:
    print("  The table's global is NOT backed either -- so the whole chain runs on")
    print("  unbacked memory, and the memory manager IS the thing to change.")
