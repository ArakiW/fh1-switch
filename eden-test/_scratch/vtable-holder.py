"""Find the object that holds the vtable containing sub_8315E8A8 -- the slot writer.

Correction, 2026-10-18: the runtime scan I built looked for the ORDINAL TABLE START
(0x823C8C38) and reported NO HIT for both targets. That was my targeting error, and
the scan's own message said so ("it does not mean the table is unreachable"): the
2400-slot runs at 0x8236xxxx / 0x823Cxxxx are the XEX module's ordinal function
table (the thing ppc_func_mappings.bin encodes), which is indexed by ordinal and is
NOT pointed at by any object. Nothing ever stores a pointer to its base.

What IS pointed at is the real vtable. 0x8315E8A8 has two occurrences in the image:

    guest 0x823C93B0  inside the 2400-slot ordinal table   <- not a vtable
    guest 0x831F780C  inside image.data, neighbours almost
                      all zero, with 0x8315E870 just before  <- a small vtable

This script scans the image for pointers to the neighbourhood of 0x831F780C so the
holder of that vtable can be named, and prints the neighbourhood verbatim so the
"small vtable" claim is checkable rather than asserted.
"""
import struct
import sys

IMG = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
DELTA = 0x82000000
data = open(IMG, "rb").read()


def w(g):
    o = g - DELTA
    if o < 0 or o + 4 > len(data):
        return None
    return struct.unpack(">I", data[o:o + 4])[0]


SLOT = 0x831F780C          # where 0x8315E8A8 lives, second occurrence
print("image %d bytes, DELTA=0x%08X" % (len(data), DELTA))

print("\n--- neighbourhood of the slot at 0x%08X (16 words) ---" % SLOT)
for i in range(-8, 8):
    g = SLOT + i * 4
    v = w(g)
    mark = ""
    if v == 0x8315E8A8:
        mark = "  <== sub_8315E8A8 (the SLOT WRITER)"
    elif v == 0x8315E870:
        mark = "  (its neighbour, also a code pointer)"
    elif v and 0x82000000 <= v <= 0x84000000:
        mark = "  (code-range)"
    print("  [%08X] %s%s" % (g, ("%08X" % v) if v is not None else "--------", mark))

# Where does a vtable START for this slot? Walk back over a short run of code
# pointers, stopping at the first non-pointer or after 16 slots.
start = SLOT
for _ in range(16):
    p = w(start - 4)
    if p is not None and 0x82000000 <= p <= 0x84000000:
        start -= 4
    else:
        break
print("\n  probable vtable start = 0x%08X  (%d words before the slot)"
      % (start, (SLOT - start) // 4))

print("\n--- who stores a pointer to that neighbourhood? ---")
targets = []
for cand in (start, start - 4, start + 4, start + 8, SLOT):
    if cand not in targets:
        targets.append(cand)
for t in targets:
    pat = struct.pack(">I", t)
    hits = []
    i = 0
    while True:
        i = data.find(pat, i)
        if i < 0:
            break
        hits.append(i + DELTA)
        i += 1
    print("  pointers to 0x%08X : %d %s" % (t, len(hits), [hex(h) for h in hits[:10]]))

# Also: is the slot itself reachable as an immediate in code? The dispatch may load
# it from a fixed address rather than through an object, in which case the code that
# does so would contain the address as a decoded constant. That is a cheap check and
# it separates "held by an object" from "absolute address in code".
print("\n--- is 0x%08X an immediate anywhere? (decoded-constant search is a code-side "
      "question, so this only checks the data image) ---" % SLOT)
