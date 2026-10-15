#!/usr/bin/env python3
"""Who writes the handle that a blocked guest thread waits on?

The reader is located. sub_82A6C940 (pinyon_shift_recomp.37.cpp:20274) computes
the base as a compile-time constant:

    lis  r11,-31951        // 0x82A60000
    addi r31,r11,25648     // r31 = 0x82A66440

and then, at loc_82A6C9FC, does `lwz r3,52(r31)` -- the wait handle lives at guest
0x82A6646C. Offsets read by that same function: +16 (the critical section),
+52 (handle), +128, +212, +304.

That base is recomputed rather than passed, so it is never spilled and never
appears on a stack -- which is why a scan of blocked threads' stacks found nothing
(0 hits, 1,045 thread-passes). The probe was right; the assumption that the
struct was caller-local was wrong.

So the producer is whoever STORES into that global at +52. This script finds the
functions that both materialise the base and write 52 bytes into something derived
from it. Matching is per-function, not per-line: `lis r11,-31951` alone is far too
common (8,657 sites), because 0x82A60000 is a page base used everywhere.
"""
import re
import sys
from pathlib import Path

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")

DEF = re.compile(r"^DEFINE_REX_FUNC\((\w+)\)")
# lis rX,-31951  ->  0x82A60000
LIS = re.compile(r"ctx\.r(\d+)\.s64 = -2093940736;")
# addi rY,rX,25648  ->  base
ADDI = re.compile(r"ctx\.r(\d+)\.s64 = ctx\.r(\d+)\.s64 \+ 25648;")
# any addi rY,rX,OFFSET  ->  a derived pointer
DERIVED = re.compile(r"ctx\.r(\d+)\.s64 = ctx\.r(\d+)\.s64 \+ (-?\d+);")
STORE = re.compile(r"REX_STORE_(?:U32|U64)\(\s*ctx\.r(\d+)\.u32 \+ (-?\d+)\s*,")
LOAD = re.compile(r"REX_LOAD_(?:U32|U64)\(\s*ctx\.r(\d+)\.u32 \+ (-?\d+)\s*\)")
CALL = re.compile(r"__imp__(\w+)\(ctx, base\)")

BASE_PAGE_REG = "-31951"
BASE_ADD = "25648"
# Offsets are relative to the page 0x82A60000, not to the struct.
BASE_OFF = 25648      # struct base   0x82A66440
TARGET = BASE_OFF + 52  # wait handle   0x82A6646C


def analyse(path: Path):
    out = []
    cur_name = None
    cur = []
    for line in path.read_text(errors="replace").splitlines():
        m = DEF.match(line)
        if m:
            if cur_name:
                out.append((cur_name, cur))
            cur_name = m.group(1)
            cur = []
        elif cur_name is not None:
            cur.append(line)
    if cur_name:
        out.append((cur_name, cur))
    return out


def main():
    readers, writers, both = [], [], []
    files = sorted(GEN.glob("pinyon_shift_recomp.*.cpp"))
    for path in files:
        for name, body in analyse(path):
            text = "\n".join(body)

            # Registers holding the PAGE 0x82A60000.
            page_regs = {m.group(1) for m in LIS.finditer(text)}
            if not page_regs:
                continue

            # derived[reg] = that register's offset from the page, in bytes.
            # Seeded by `lis rX,-31951` itself (offset 0), then extended by every
            # `addi rY,rX,N`, following one level of indirection through itself.
            # The first version of this script keyed base_regs on the `+ 25648`
            # line and then looked for `src in base_regs` in the derivation pass,
            # which can never fire: the source of `+ 25648` is a PAGE register,
            # not a base register. It reported 0 writers AND 0 readers, including
            # for sub_82A6C940, which is known to read +52. A checker that cannot
            # find the case it was written to find is a broken checker.
            derived = {r: 0 for r in page_regs}
            store_hits, load_hits = [], []
            for raw in body:
                for m in DERIVED.finditer(raw):
                    dst, src, off = m.group(1), m.group(2), int(m.group(3))
                    if src in page_regs:
                        derived[dst] = off
                    elif src in derived:
                        derived[dst] = derived[src] + off
                for m in STORE.finditer(raw):
                    reg, off = m.group(1), int(m.group(2))
                    if reg in derived:
                        store_hits.append(derived[reg] + off)
                for m in LOAD.finditer(raw):
                    reg, off = m.group(1), int(m.group(2))
                    if reg in derived:
                        load_hits.append(derived[reg] + off)

            writes = sorted(set(store_hits))
            loads = sorted(set(load_hits))
            # The offsets above are relative to the PAGE 0x82A60000, not to the
            # struct. The struct base is page+25648, so the wait handle is at
            # page+25648+52. Testing for a bare 52 is the second bug in this
            # script: it produced 2 writers / 39 readers, none of which was
            # sub_82A6C940 -- the function this whole exercise is about, and a
            # known reader. A checker that cannot find the case it was written to
            # find is a broken checker, so the known reader is now an assertion.
            if TARGET in writes:
                writers.append((path.name, name, [o - BASE_OFF for o in writes]))
            if TARGET in loads:
                readers.append((path.name, name, [o - BASE_OFF for o in loads]))
            if TARGET in writes and TARGET in loads:
                both.append((path.name, name))

    print(f"scanned {len(files)} recomp files")
    print(f"struct base  = 0x{BASE_OFF:08X} relative to page 0x82A60000 -> 0x82A{BASE_OFF + 0x60000:06X}")
    print(f"wait handle  = 0x{TARGET:08X} relative to page -> 0x82A{TARGET + 0x60000:06X}")
    print()
    known_reader = "sub_82A6C940"
    hit = [r for r in readers if r[1] == known_reader]
    if hit:
        print(f"SELF-TEST PASS: known reader {known_reader} found in {hit[0][0]}")
    else:
        print(f"SELF-TEST FAIL: known reader {known_reader} NOT among readers.")
        print("  The checker is wrong. Do not trust any number below.")
        return 2
    print()
    print(f"functions that WRITE the wait handle : {len(writers)}")
    print(f"functions that READ  the wait handle : {len(readers)}")
    print(f"functions that do both               : {len(both)}")
    print()
    print("=== WRITERS (the producers) ===")
    for f, n, w in writers[:40]:
        print(f"  {f}  {n}   struct offsets written={w}")
    if len(writers) > 40:
        print(f"  ... and {len(writers)-40} more")
    print()
    print("=== READERS ===")
    for f, n, l in readers[:40]:
        print(f"  {f}  {n}   struct offsets read={l}")
    if len(readers) > 40:
        print(f"  ... and {len(readers)-40} more")
    return 0


if __name__ == "__main__":
    sys.exit(main())
