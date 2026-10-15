import os, struct

P = r"E:/AI/FH1_SWITCH/.local/game/base2/default.xex"
d = open(P, "rb").read()

for cand in (0x4000,):
    print("=== file offset %s ===" % hex(cand))
    b = d[cand:cand+0x60]
    print("raw :", b.hex())
    for endian, tag in ((">", "BIG"), ("<", "LIT")):
        e = endian
        try:
            mach, nsec, ts = struct.unpack_from(e + "HHI", d, cand + 4)
            optsize, chars = struct.unpack_from(e + "HH", d, cand + 20)
            magic = struct.unpack_from(e + "H", d, cand + 24)[0]
            print("  %s: mach=%04X nsec=%d optsize=%d optmagic=%04X" % (tag, mach, nsec, optsize, magic))
            if magic in (0x10B, 0x20B) and 1 <= nsec <= 96:
                opt = cand + 24
                imgbase = struct.unpack_from(e + "I", d, opt + 28)[0]
                szimg   = struct.unpack_from(e + "I", d, opt + 56)[0]
                entry   = struct.unpack_from(e + "I", d, opt + 16)[0]
                print("     ImageBase=%08X SizeOfImage=%08X EntryRVA=%08X" % (imgbase, szimg, entry))
                sectab = opt + optsize
                secs = []
                print("     %-10s %-10s %-10s %-10s %-10s" % ("name","VirtSize","VirtAddr","RawSize","RawPtr"))
                for i in range(nsec):
                    o = sectab + i*40
                    nm = d[o:o+8].rstrip(b"\0").decode("latin-1")
                    vs, va, rs, rp = struct.unpack_from(e + "IIII", d, o+8)
                    secs.append((nm, va, vs, rs, rp))
                    print("     %-10s %08X   %08X   %08X   %08X" % (nm, vs, va, rs, rp))
                print()
                for t in (0x82005F11, 0x82005F48, 0x8200628E):
                    off = t - imgbase
                    hit = next(((nm, off-va) for nm, va, vs, rs, rp in secs
                                if va <= off < va + max(vs, rs)), None)
                    if hit:
                        print("     %08X  img_off=%06X -> %s + %06X" % (t, off, hit[0], hit[1]))
                    else:
                        print("     %08X  img_off=%06X -> *** NO SECTION ***" % (t, off))
        except Exception as ex:
            print("  %s: parse failed: %s" % (tag, ex))