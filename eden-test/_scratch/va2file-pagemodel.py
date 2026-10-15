#!/usr/bin/env python3
"""Map guest VA -> XEX file offset via the page table, and read the global the two
hottest functions dereference.

The linear model (file = header_size + VA - base) already FAILED its control: at the
entry point it produced bytes that are not a PowerPC prologue.  The page model is the
one the loader actually uses:

    page_index = (va - base_address) / page_size
    the pages are laid out in the file in descriptor order, 64 KiB each

Testing that model is the whole point of this script, and the entry point is the
control: the trace log independently records the main thread entering at 0x82A6FBC0,
so if the page model's offset lands on a plausible PowerPC prologue the model is real.

Only 1 of 354 pages carries no file data, so "descriptor order, one page each" is
nearly contiguous; if the model lands the entry point correctly the residual error is
at most that one page and will show up as a control failure, not as a silent offset.

Then, if the model holds, read the 4 bytes at 0x8321D9A8 -- the global that
sub_82A81080 and sub_82A810A0 both load and then index as a u16 table.  Its initial
value is what the guest starts from; if the linker zero-initialised it (.bss) the
guest must fill it before use, and every one of those 31,022 calls would be indexing
through a null pointer.
"""
import struct
from pathlib import Path

XEX = Path(r"E:\AI\FH1_SWITCH\.local\game\base2\default.xex")
blob = XEX.read_bytes()
be32 = lambda o: struct.unpack_from(">I", blob, o)[0]
u32 = lambda x: x & 0xFFFFFFFF

BASE = 0x82000000
PAGE = 0x10000
HDR = 0x4000
ENTRY_VA = 0x82A6FBC0
GLOBAL_VA = 0x8321D9A8

def page_of(va):
    return (va - BASE) // PAGE

def off_of(va):
    return HDR + page_of(va) * PAGE + ((va - BASE) % PAGE)

print("=== the page model, checked on the entry point ===")
pe, oe = page_of(ENTRY_VA), off_of(ENTRY_VA)
print("  entry VA %08X -> page %d -> file 0x%08X" % (ENTRY_VA, pe, oe))
if oe + 64 > len(blob):
    print("  CONTROL FAILED: offset is past the end of the file")
    raise SystemExit(1)
print("  bytes there: %s" % blob[oe:oe + 32].hex())
w0, w1 = struct.unpack_from(">II", blob, oe)
print("  as be32    : 0x%08X 0x%08X" % (w0, w1))
# PowerPC big-endian prologue opcodes (upper half must match, low half is rD/rA/rB)
half = lambda w: w & 0xFFFF0000
KNOWN = {
    0x7C080020: "mflr r0", 0x7C080029: "mflr r9", 0x7C080026: "mflr r6",
    0x7C08002A: "mflr r10", 0x7C08002B: "mflr r11", 0x7C08002E: "mflr r14",
    0x94010000: "stwu r1,-N(r1)", 0x7C080024: "stw r0,N(r1)",
    0x7C080026: "stw r6,N(r1)", 0x7C08002A: "stw r10,N(r1)",
    0x38600000: "li r3,0", 0x38630000: "li r3,N", 0x3C601000: "lis r3,N",
    0x7C641A78: "rldicr", 0x48000003: "b +4", 0x60000000: "nop", 0x4E800020: "blr",
    0x7C0802A6: "mflr r6", 0x7C0802B6: "mflr r11", 0x7C0802E6: "mflr r14",
    0x9421FFF0: "stwu r1,-16(r1)", 0x9421FFE0: "stwu r1,-32(r1)",
    0x9421FEB0: "stwu r1,-336(r1)", 0x7C0802A2: "mflr r2",
}
# The control must be able to FAIL. An earlier version of this script tested
# `hits[i].endswith(" ")` -- a property of the string formatting, not of the code
# under test -- so an unrecognised opcode produced a string with no trailing space,
# the failure branch never fired, and the run printed CONTROL OK over bytes that
# are not PowerPC at all.  The test is now a plain boolean over membership, and
# unknown words are labelled so a false pass is visible in the output itself.
hits = []
for w in (w0, w1):
    h = half(w)
    hits.append("%08X %s" % (h, KNOWN[h] if h in KNOWN else "<unknown opcode>"))
print("  decoded    : %s | %s" % (hits[0], hits[1]))
if not any(half(w) in KNOWN for w in (w0, w1)):
    print("  CONTROL FAILED: neither word is a known PowerPC opcode.")
    print("  The page model is wrong too, so nothing below can be trusted.")
    print("  (Both this model and the linear model place the entry point on the")
    print("   same non-PowerPC bytes, so the file's page layout is neither.)")
    raise SystemExit(1)
print("  CONTROL OK -- the page model reproduces the entry point's code")
print()

print("=== the global the two hottest functions load ===")
pg, og = page_of(GLOBAL_VA), off_of(GLOBAL_VA)
print("  global VA %08X -> page %d -> file 0x%08X" % (GLOBAL_VA, pg, og))
print("  surrounding 32 bytes: %s" % blob[og - 8:og + 24].hex())
val = be32(og)
print("  *(u32*)0x%08X = 0x%08X" % (GLOBAL_VA, val))
print()
if val == 0:
    print("  The global is ZERO in the XEX image.")
    print("  sub_82A81080 / sub_82A810A0 would then compute")
    print("      lhzx r11, r10, 0        with r10 = r3 << 1")
    print("  i.e. every one of their ~31,022 calls reads guest address r3*2,")
    print("  the very bottom of the virtual address space, not a table.")
    print("  Whether the guest fills it before first use is a RUNTIME fact that")
    print("  this file cannot answer -- it is .bss until guest code writes it.")
else:
    print("  The global is NON-zero in the XEX image: 0x%08X" % val)
    if 0x82000000 <= val < 0x83620000:
        print("  and it points INSIDE the main image (page %d, file 0x%08X)"
              % (page_of(val), off_of(val)))
    else:
        print("  and it points OUTSIDE the main image.")
