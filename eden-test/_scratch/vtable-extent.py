"""Extend the two vtable hits backwards to their table starts, then find whatever
points at those starts.

What is already established (source-level):
  0x832E6404 is written by exactly one function, sub_82C00E10.
  Its only slot-passing caller is sub_8315E8A8, which has zero direct branch sites,
  so it is a virtual method. The image contains its pointer at guest 0x823C93B0,
  inside a run of (code-pointer, 40xxxxxx descriptor) pairs -- the XEX vft layout.
  For comparison, sub_8255AE10 sits at guest 0x8236F878 in a table of the same shape,
  and sub_8255AE80 (the main thread's wait) is three slots further along, which means
  those two are virtual methods of the SAME object.

This script finds where each run starts and who points at it. The run-start scan
verifies the alternating pattern as it goes and stops at the first word that breaks
it, so a "table" claim is only made where the pattern actually holds -- otherwise the
honest output is "run start not established".
"""
import struct
import sys

IMG = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
DELTA = 0x82000000
data = open(IMG, "rb").read()


def w(guest):
    off = guest - DELTA
    if off < 0 or off + 4 > len(data):
        return None
    return struct.unpack(">I", data[off:off + 4])[0]


def is_code(v):
    return v is not None and 0x82000000 <= v <= 0x84000000


def is_desc(v):
    # the 40xxxxxx method-descriptor words that alternate with code pointers
    return v is not None and 0x40000000 <= v <= 0x41000000


def run_start(guest):
    """Walk back while the (code, desc) pairing holds, aligned to a code slot.

    PHASE, corrected 2026-10-18: the first version required a DESCRIPTOR at g-8 and
    a CODE pointer at g-4, which is the wrong phase for this layout -- it reported
    "0 slots before" for a slot that plainly has 14 code/desc pairs before it, and
    then ran forward into its own 512 cap. A table-extent claim computed with the
    wrong phase is worse than no claim, so the pattern is asserted in the same place
    the extent is reported.
    """
    g = guest
    if not is_code(w(g)):
        return None, 0
    steps = 0
    while True:
        p = w(g - 8)
        d = w(g - 4)
        if not (is_code(p) and is_desc(d)):
            break
        g -= 8
        steps += 1
        if steps > 4096:
            break
    return g, steps


def run_len(guest):
    g = guest
    steps = 0
    while True:
        c = w(g)
        d = w(g + 4)
        if not (is_code(c) and is_desc(d)):
            break
        g += 8
        steps += 1
        if steps > 512:
            break
    return steps


for label, guest in (("writer  sub_8315E8A8", 0x823C93B0),
                     ("worker  sub_8255AE10", 0x8236F878)):
    start, back = run_start(guest)
    fwd = run_len(guest)
    print("=== %s  slot at 0x%08X" % (label, guest))
    print("    table start = 0x%08X  (%d slots before, %d from here forward)"
          % (start, back, fwd))
    print("    slot offset within table = +0x%X  (method #%d)"
          % (guest - start, (guest - start) // 8))
    ptr = struct.pack(">I", start)
    hits = []
    i = 0
    while True:
        i = data.find(ptr, i)
        if i < 0:
            break
        hits.append(i + DELTA)
        i += 1
    print("    pointers to 0x%08X found in the image: %d %s"
          % (start, len(hits), [hex(h) for h in hits[:8]]))
    print()
