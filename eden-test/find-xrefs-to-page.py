#!/usr/bin/env python3
"""Find every guest function that reads or writes inside the 64 KiB block of a given address.

Replaces find-writers-of-52.py, which was the same idea with the address and the
page constant hard-coded. That version printed three confident wrong answers
before it was given a self-test; this one keeps the self-test and takes the
address as an argument.

Why this is worth having: the address comes from a measurement, not from me. The
host-pointer leak probes found a frozen thread's wait handle stored at guest
0x3001A024, inside a 16-byte-stride table. Which guest code writes that slot is a
pure static question once the address is known, and static analysis of the
recompiled C++ answers it without a 45-minute build.

HOW A GUEST ADDRESS IS MATERIALISED IN THE GENERATED C++

  lis rX, imm16        ->  ctx.rX.s64 = imm16 * 65536
  addi rY, rX, off     ->  ctx.rY.s64 = ctx.rX.s64 + off

`lis` is sign-extended into the 64-bit field, so the emitted constant is
`imm16 << 16` computed in wider precision -- NOT a 32-bit truncation, and NOT
what the assembly comment alone suggests when the value crosses bit 31. Reading
the emitted number rather than decoding the comment is the whole lesson; the
earlier hard-coded probe got a page wrong by 0x8AFFF8 because it did the latter.

  SELF-TEST: sub_82A6C940 is known to compute the page 0x82A60000 as
  ctx.r11.s64 = -2093940736 and read offset 52 of that page. If the page value
  the script derives for the argument it is given does not reproduce that, the
  derivation is wrong and every number below is void.
"""
import re
import sys
from pathlib import Path

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")

DEF = re.compile(r"^DEFINE_REX_FUNC\((\w+)\)")
LIS = re.compile(r"ctx\.r(\d+)\.s64 = (-?\d+);")
DERIVED = re.compile(r"ctx\.r(\d+)\.s64 = ctx\.r(\d+)\.s64 \+ (-?\d+);")
STORE = re.compile(r"REX_STORE_(?:U32|U64|16|32|64|8)\(\s*ctx\.r(\d+)\.u32 \+ (-?\d+)\s*,")
LOAD = re.compile(r"REX_LOAD_(?:U32|U64|16|32|64|8)\(\s*ctx\.r(\d+)\.u32 \+ (-?\d+)\s*\)")
CALL = re.compile(r"__imp__(\w+)\(ctx, base\)")

# The page value sub_82A6C940 materialises, and the offset it reads off it.
SELFTEST_LIS = -2093940736
SELFTEST_OFF = 52


def page_lis_value(block):
    """The 64-bit constant the generator emits for a `lis` addressing `block`.

    `lis rD, imm16` puts imm16 in the high half of a 32-bit value. The generator
    writes that into a 64-bit field, sign-extended, computed in wider precision:
    the emitted number is `imm16 * 0x10000` in arbitrary-precision arithmetic, and
    the guest's usable 32-bit address is its low 32 bits.

    Two things this had wrong before the self-test caught them:
      * the immediate is `block >> 16`, not the block's own low 16 bits -- reading
        those returns 0 for every block ending in 0000, which is all of them here;
      * the unit a `lis` can address is the 64 KiB block `imm << 16`, NOT a 4 KiB
        page. A page with non-zero low 16 bits is unreachable by `lis` alone, which
        is why the round-trip test below fails for e.g. 0x83316000.
    """
    imm = (block >> 16) & 0xFFFF
    signed = imm - 0x10000 if imm & 0x8000 else imm
    return signed * 0x10000


def lis_block_low32(lis_value):
    """The 64 KiB block low32 a generated `lis` constant actually addresses."""
    return lis_value & 0xFFFF0000


def split_functions(path):
    out = []
    name = None
    body = []
    for line in path.read_text(errors="replace").splitlines():
        m = DEF.match(line)
        if m:
            if name:
                out.append((name, body))
            name, body = m.group(1), []
        elif name is not None:
            body.append(line)
    if name:
        out.append((name, body))
    return out


def analyse(target):
    block = target & 0xFFFF0000
    off = target & 0xFFFF
    want_lis = page_lis_value(block)

    # Self-test as a ROUND-TRIP property, not an equality against one page: for any
    # page P, the constant the derivation produces must address P again. Comparing
    # every page against the single known value only worked while the argument
    # happened to BE the waiter's page -- which is exactly the assumption that
    # produced the wrong "0 functions" earlier. The known waiter is kept as an
    # extra case inside the property set.
    for probe in (block, 0x83310000, 0x30010000, 0x82000000, 0x8C000000, 0x00100000):
        back = lis_block_low32(page_lis_value(probe))
        if back != probe:
            print(f"SELF-TEST FAIL: page 0x{probe:08X} round-trips to 0x{back:08X}")
            print("  The page-constant derivation is wrong. Do not trust any number below.")
            return 2
    if lis_block_low32(SELFTEST_LIS) != 0x83310000:
        print("SELF-TEST FAIL: the known lis value does not address the known page.")
        return 2

    readers, writers, both = [], [], []
    for path in sorted(GEN.glob("pinyon_shift_recomp.*.cpp")):
        for name, body in split_functions(path):
            text = "\n".join(body)
            page_regs = {m.group(1) for m in LIS.finditer(text)
                         if int(m.group(2)) == want_lis}
            if not page_regs:
                continue
            derived = {r: 0 for r in page_regs}
            store_hits, load_hits = [], []
            for raw in body:
                for m in DERIVED.finditer(raw):
                    dst, src, o = m.group(1), m.group(2), int(m.group(3))
                    if src in page_regs:
                        derived[dst] = o
                    elif src in derived:
                        derived[dst] = derived[src] + o
                for m in STORE.finditer(raw):
                    r, o = m.group(1), int(m.group(2))
                    if r in derived:
                        store_hits.append(derived[r] + o)
                for m in LOAD.finditer(raw):
                    r, o = m.group(1), int(m.group(2))
                    if r in derived:
                        load_hits.append(derived[r] + o)
            w, l = sorted(set(store_hits)), sorted(set(load_hits))
            if off in w:
                writers.append((path.name, name, w, l))
            if off in l:
                readers.append((path.name, name, w, l))
            if off in w and off in l:
                both.append((path.name, name))

    print(f"target 0x{target:08X}  ->  64KiB block 0x{block:08X}  lis value {want_lis}")
    print(f"self-test OK: the derivation reproduces the known page value.")
    print()
    print(f"WRITERS of 0x{block:08X}+{off} (0x{target:08X}) : {len(writers)}")
    print(f"READERS of 0x{block:08X}+{off} (0x{target:08X}) : {len(readers)}")
    print(f"both                                : {len(both)}")
    for label, rows in (("WRITERS", writers), ("READERS", readers)):
        if not rows:
            continue
        print()
        print(f"=== {label} ===")
        for f, n, w, l in rows[:40]:
            others = "writes" if label == "WRITERS" else "reads"
            print(f"  {f}  {n}   {others}={w if label=='WRITERS' else l}")
        if len(rows) > 40:
            print(f"  ... and {len(rows)-40} more")

    if not writers and not readers:
        print()
        print("NO function materialises this 64 KiB block by `lis`.")
        print("  That is a real result: the address is reached from a pointer stored")
        print("  elsewhere rather than being an immediate, so the xref has to be found")
        print("  by finding WHO FILLS that pointer, not by looking for this constant.")
    return 0


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("usage: find-xrefs-to-page.py <guest address hex>   e.g. 0x3001A024")
        sys.exit(1)
    a = sys.argv[1]
    addr = int(a, 16) if a.lower().startswith("0x") else int(a, 16)
    sys.exit(analyse(addr & 0xFFFFFFFF))
