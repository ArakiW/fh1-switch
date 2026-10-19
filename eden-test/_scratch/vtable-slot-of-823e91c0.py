"""Two things the previous attempt got wrong and one thing it accidentally found.

1. WRONG REGEX.  The generated indirect call is
       REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
   not ctx.rN.u32 -- the value is moved into the count register by `mtctr` first, so
   looking for an rN there found zero sites and I almost recorded "sub_824843E8 has no
   indirect dispatch", which is the opposite of the truth.

2. THE VTABLE SLOT.  The 32-bit value 0x823E91C0 occurs EXACTLY ONCE in the whole
   decrypted image.  A single occurrence of a function address in guest data is what a
   virtual-method slot looks like.  So this script locates that one occurrence, walks
   the short run of code pointers around it to find the table start, and then finds
   what points at that start -- which is the object.

Nothing here guesses an offset: guest = file offset + 0x82000000, a calibration that
was validated by a hard landmark earlier.
"""
import os
import re
import struct

IMG = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
TARGET = 0x823E91C0
LO, HI = 0x82000000, 0x84000000


def sext32(v):
    v &= 0xFFFFFFFF
    return v - 0x100000000 if v & 0x80000000 else v


def main():
    data = open(IMG, "rb").read()
    pat = struct.pack(">I", TARGET)

    print("=== every occurrence of 0x%08X in the image ===" % TARGET)
    occ = []
    i = 0
    while True:
        i = data.find(pat, i)
        if i < 0:
            break
        occ.append(i)
        i += 1
    for off in occ:
        g = off + 0x82000000
        print("  file 0x%08X -> guest 0x%08X" % (off, g))
        lo, hi = max(0, off - 24), min(len(data), off + 28)
        words = []
        for w in range(lo - (lo % 4), hi - 3, 4):
            v = struct.unpack(">I", data[w:w + 4])[0]
            mark = ""
            if w == off:
                mark = "   <== sub_823E91C0"
            elif LO <= v <= HI:
                mark = "  (code-range)"
            words.append("[%08X]%08X%s" % (w + 0x82000000, v, mark))
        print("     " + " ".join(words))

    # walk back over code pointers to find a table start
    def w(g):
        o = g - 0x82000000
        if o < 0 or o + 4 > len(data):
            return None
        return struct.unpack(">I", data[o:o + 4])[0]

    for off in occ:
        slot = off + 0x82000000
        start = slot
        for _ in range(32):
            p = w(start - 4)
            if p is not None and LO <= p <= HI:
                start -= 4
            else:
                break
        fwd = slot
        for _ in range(32):
            p = w(fwd + 4)
            if p is not None and LO <= p <= HI:
                fwd += 4
            else:
                break
        print()
        print("  slot 0x%08X : short code-pointer run 0x%08X .. 0x%08X (%d slots)"
              % (slot, start, fwd, (fwd - start) // 4 + 1))
        for cand in (start - 4, start, start + 4):
            p2 = struct.pack(">I", cand)
            hits = []
            j = 0
            while True:
                j = data.find(p2, j)
                if j < 0:
                    break
                hits.append(j + 0x82000000)
                j += 1
            print("    pointers to 0x%08X : %d %s" % (cand, len(hits),
                                                     [hex(h) for h in hits[:8]]))

    # the corrected site scan inside sub_824843E8
    print()
    print("=== sub_824843E8: corrected indirect-dispatch scan (ctx.ctr.u32) ===")
    p = os.path.join(GEN, "pinyon_shift_recomp.72.cpp")
    lines = open(p, "r", encoding="latin-1").read().split("\n")
    d = re.compile(r"^DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]+)\)")
    ind = re.compile(r"REX_CALL_INDIRECT_FUNC\(ctx\.ctr\.u32\)")
    mt = re.compile(r"ctx\.ctr\.u64 = ctx\.r(\d+)\.u64;")
    start = None
    for i, L in enumerate(lines):
        m = d.match(L)
        if m and m.group(1) == "sub_824843E8":
            start = i
            break
    if start is None:
        print("  body not found")
        return
    depth, began, end = 0, False, start
    for j in range(start, len(lines)):
        for ch in lines[j]:
            if ch == "{":
                depth += 1
                began = True
            elif ch == "}":
                depth -= 1
        if began and depth <= 0:
            end = j
            break
    body = lines[start:end + 1]
    n = sum(1 for L in body if ind.search(L))
    print("  body lines %d..%d   indirect sites: %d" % (start + 1, end + 1, n))


if __name__ == "__main__":
    main()
