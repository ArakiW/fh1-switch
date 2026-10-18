"""Where does the vtable slot for 0x8315E8A8 live in the guest image?

Established so far, all from source or from a direct read:
  * slot 0x832E6404 is written by exactly one function, sub_82C00E10
    (mr r31,r3 / bl sub_82A6DCB8 / stw r3,0(r31)), and its only caller that
    passes the slot is sub_8315E8A8.
  * sub_8315E8A8 has ZERO direct branch sites tree-wide, so it is reached only
    through an indirect dispatch -- i.e. a function-pointer slot.
  * The decrypted image is fh1_image_82000000.bin and guest = file offset + 0x82000000
    (validated by a hard landmark earlier).

So: find the 4-byte pointer 0x8315E8A8 inside the image, report the guest address of
the slot, and dump its neighbourhood. A vtable is a run of code pointers, so a hit
whose neighbours are also in 0x82xx/0x83xx is a vtable entry rather than a stray
constant -- that distinction is the whole point, so it is checked rather than assumed.

The image is big (23 MB); this is a straight byte search, no guessing.
"""
import os
import struct
import sys

IMG = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
DELTA = 0x82000000

TARGETS = {
    0x8315E8A8: "sub_8315E8A8 -> sub_82C00E10 (THE SLOT WRITER)",
    0x831DB918: "sub_831DB918 -> sub_82C00E48 (loads the slot, does not write)",
    0x8255AE10: "sub_8255AE10 (the worker thread entry, for comparison)",
}


def main():
    if not os.path.exists(IMG):
        sys.exit("missing image: " + IMG)
    data = open(IMG, "rb").read()
    print("image %s  %d bytes (%.1f MB)  DELTA=0x%08X"
          % (os.path.basename(IMG), len(data), len(data) / 1048576.0, DELTA))

    for tgt, why in TARGETS.items():
        pat = struct.pack(">I", tgt)
        idxs = []
        start = 0
        while True:
            i = data.find(pat, start)
            if i < 0:
                break
            idxs.append(i)
            start = i + 1
        print()
        print("=== 0x%08X  %s" % (tgt, why))
        print("    %d occurrence(s)" % len(idxs))
        for off in idxs[:12]:
            guest = off + DELTA
            # neighbourhood: 4 code pointers before and after
            lo = max(0, off - 16)
            hi = min(len(data), off + 20)
            words = []
            for w in range(lo - (lo % 4), hi - 3, 4):
                try:
                    v = struct.unpack(">I", data[w:w + 4])[0]
                except struct.error:
                    continue
                mark = "  <== TARGET" if w == off else ""
                if 0x82000000 <= v <= 0x84000000:
                    mark += " (code-range)"
                words.append("[%08X]%08X%s" % (w + DELTA, v, mark))
            print("    file 0x%08X -> guest 0x%08X" % (off, guest))
            print("       %s" % " ".join(words))

    # Sanity: the DELTA itself must be self-consistent, or every "guest" above is junk.
    print()
    print("sanity: first 4 bytes of the image = %s"
          % (data[:4].hex()))
    print("        image[0] as guest would be 0x%08X (should be MZ's 0x82000000 image base)" % DELTA)


if __name__ == "__main__":
    sys.exit(main())
