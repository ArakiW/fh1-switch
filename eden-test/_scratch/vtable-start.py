"""Find the vtable START for sub_823E91C0's slot, then whatever points at it.

The previous attempt walked back over a run of CODE POINTERS and stopped after one
slot, because the XEX layout INTERLEAVES a code pointer with a 40xxxxxx method
descriptor:

    [82367080] 823E9108   [82367084] 40001404
    [82367088] 823E9158   [8236708C] 40001904
    [82367090] 823E91C0   [82367094] 40000B03   <- sub_823E91C0
    [82367098] 823E91F0   [8236709C] 40003303

Stepping back 8 bytes at a time as (descriptor, code) finds the real start. Then
everything in the image that stores a pointer to that start is the object, or the
object template, that carries this vtable.
"""
import struct

IMG = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
DELTA = 0x82000000
LO, HI = 0x82000000, 0x84000000
SLOT = 0x82367090

data = open(IMG, "rb").read()


def w(g):
    o = g - DELTA
    if o < 0 or o + 4 > len(data):
        return None
    return struct.unpack(">I", data[o:o + 4])[0]


def is_code(v):
    return v is not None and LO <= v <= HI


def is_desc(v):
    return v is not None and 0x40000000 <= v <= 0x41000000


start = SLOT
# align: the slot is a code word, so the descriptor for it sits at SLOT+4 and the
# preceding code word is at SLOT-4. Walk back while (code, desc) pairs hold.
pairs = 0
while True:
    c = w(start - 8)
    d = w(start - 4)
    if is_code(c) and is_desc(d):
        start -= 8
        pairs += 1
        if pairs > 512:
            break
    else:
        break

end = SLOT
fwd = 0
while True:
    d = w(end + 4)
    c = w(end + 8)
    if is_code(c) and is_desc(d):
        end += 8
        fwd += 1
        if fwd > 512:
            break
    else:
        break

print("vtable run: 0x%08X .. 0x%08X" % (start, end))
print("  %d slots, sub_823E91C0 is method #%d (offset +0x%X)"
      % ((end - start) // 8 + 1, (SLOT - start) // 8, SLOT - start))

print("\n--- the whole table, verbatim ---")
for g in range(start, end + 8, 8):
    c, d = w(g), w(g + 4)
    tag = "   <== sub_823E91C0" if g == SLOT else ""
    # name each code pointer from the registration table when we can
    print("  [%08X] %08X  %08X%s" % (g, c, d, tag))

print("\n--- what stores a pointer to the table start 0x%08X ? ---" % start)
for cand in (start, start - 4, start + 8):
    p = struct.pack(">I", cand)
    hits = []
    j = 0
    while True:
        j = data.find(p, j)
        if j < 0:
            break
        hits.append(j + DELTA)
        j += 1
    print("  -> 0x%08X : %d hit(s) %s" % (cand, len(hits), [hex(h) for h in hits[:10]]))

print("\n--- for contrast: is the WHOLE table zero elsewhere? sample the file range ---")
base = start - DELTA
seg = data[base:base + ((end - start) + 16)]
print("  %d bytes of the table are non-zero in the image: %d"
      % (len(seg), sum(1 for b in seg if b)))
