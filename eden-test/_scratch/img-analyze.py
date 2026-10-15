import struct, os

P = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
d = open(P, "rb").read()
print("image:", len(d), "B = 0x%X" % len(d))
print("MZ:", d[:2])

e_lfanew, = struct.unpack_from("<I", d, 0x3C)
print("e_lfanew: 0x%X" % e_lfanew)
p = e_lfanew
sig = d[p:p+4]
print("PE sig at 0x%X: %r" % (p, sig))

# The XEX2 PE headers are LITTLE-endian: machine F201 LE = 0x01F2 =
# IMAGE_FILE_MACHINE_POWERPC, and optmagic 0B01 LE = 0x010B = PE32.  Reading
# them big-endian yields machine=0x01C2-ish garbage and 3584 sections.
mach, nsec, ts = struct.unpack_from("<HHI", d, p+4)
optsz, chars = struct.unpack_from("<HH", d, p+20)
opt = p + 24
magic, = struct.unpack_from("<H", d, opt)
print("machine=%04X nsec=%d optsize=%d optmagic=%04X chars=%04X" % (mach, nsec, optsz, magic, chars))
imgbase, = struct.unpack_from("<I", d, opt + 28)
szimg, = struct.unpack_from("<I", d, opt + 56)
ep, = struct.unpack_from("<I", d, opt + 16)
print("ImageBase=%08X SizeOfImage=%08X(%X) EntryRVA=%08X" % (imgbase, szimg, szimg, ep))

def safe(nm):
    return "".join(c if 32 <= ord(c) < 127 else "." for c in nm)

sectab = opt + optsz
secs = []
print()
print("%-10s %-10s %-10s %-10s %-10s" % ("name","VirtSize","VirtAddr","RawSize","RawPtr"))
for i in range(nsec):
    o = sectab + i*40
    nm = safe(d[o:o+8].rstrip(b"\0").decode("latin-1"))
    vs, va, rs, rp = struct.unpack_from("<IIII", d, o+8)
    secs.append((nm, va, vs, rs, rp))
    print("%-10s %08X   %08X   %08X   %08X" % (nm, vs, va, rs, rp))

print()
print("=== search the WHOLE image for references to 0x82A74820 (PPC big-endian) ===")
for t in (0x82A74820, 0x82A746F8, 0x82A7A280, 0x82A73840, 0x82A75328, 0x82A7E930):
    pat4 = struct.pack(">I", t)
    hits = []
    i = d.find(pat4)
    while i >= 0 and len(hits) < 40:
        hits.append(i)
        i = d.find(pat4, i+1)
    # which section?
    def sec_of(off):
        for nm, va, vs, rs, rp in secs:
            if rp <= off < rp + rs:
                return "%s + 0x%X  (guest %08X)" % (nm, off - rp, imgbase + va + (off - rp))
        return "raw-file (not in any raw section)"
    print("  %08X : %d hit(s)" % (t, len(hits)))
    for h in hits[:12]:
        print("       file+0x%07X  %s" % (h, sec_of(h)))

print()
print("=== control-flow check: can a `bl` reach it? (PC-relative) ===")
# disassembling is out of scope here; report the neighbourhood bytes instead
for t in (0x82A74820,):
    pat4 = struct.pack(">I", t)
    i = d.find(pat4)
    while i >= 0:
        lo = max(0, i-16)
        print("  around file+0x%07X: %s" % (i, d[lo:i+20].hex()))
        i = d.find(pat4, i+1)