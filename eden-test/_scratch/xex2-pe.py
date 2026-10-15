import os, struct

P = r"E:/AI/FH1_SWITCH/.local/game/base2/default.xex"
d = open(P, "rb").read()
print("size:", len(d), "magic:", d[:4])

# Full scan for MZ + PE\0\0 pairs
found = []
start = 0
while True:
    i = d.find(b"MZ", start)
    if i < 0:
        break
    if i + 0x40 < len(d):
        e = struct.unpack_from("<I", d, i + 0x3C)[0]
        if 0 < e < 0x1000 and i + e + 4 <= len(d) and d[i+e:i+e+4] == b"PE\0\0":
            found.append((i, e))
            print("valid PE at file off %s (e_lfanew=%s)" % (hex(i), hex(e)))
    start = i + 2
    if len(found) > 5:
        break

if not found:
    print("no valid PE found -> section table unavailable from file")
    raise SystemExit

base, e = found[0]
p = base + e
machine, nsec, _, _, _, optsize, chars = struct.unpack_from("<HHIIIHH", d, p + 4)
opt = p + 24
magic, = struct.unpack_from("<H", d, opt)
print("machine=%04X nsec=%d optsize=%d optmagic=%04X chars=%04X" % (machine, nsec, optsize, magic, chars))
imgbase, = struct.unpack_from("<I", d, opt + 28)
sizeofimage, = struct.unpack_from("<I", d, opt + 56)
entry, = struct.unpack_from("<I", d, opt + 16)
print("ImageBase=%08X SizeOfImage=%08X EntryPoint(RVA)=%08X" % (imgbase, sizeofimage, entry))

sectab = opt + optsize
secs = []
print()
print("%-10s %-10s %-10s %-10s %-10s %-10s" % ("name","VirtSize","VirtAddr","RawSize","RawPtr","chars"))
for i in range(nsec):
    o = sectab + i*40
    nm = d[o:o+8].rstrip(b"\0").decode("latin-1")
    vsize, vaddr, rsize, rptr = struct.unpack_from("<IIII", d, o+8)
    sch = struct.unpack_from("<I", d, o+36)[0]
    secs.append((nm, vaddr, vsize, rsize, rptr))
    print("%-10s %08X   %08X   %08X   %08X   %08X" % (nm, vsize, vaddr, rsize, rptr, sch))

print()
print("=== guest addresses the parser is reading ===")
for t in [0x82005F11, 0x82005F48, 0x8200628E, 0x82005FA1]:
    off = t - imgbase
    hit = None
    for nm, vaddr, vsize, rsize, rptr in secs:
        if vaddr <= off < vaddr + max(vsize, rsize):
            hit = (nm, off - vaddr); break
    if hit:
        nm, insec = hit
        print("  %08X  img_off=%06X  ->  %-8s + %06X" % (t, off, nm, insec))
    else:
        print("  %08X  img_off=%06X  ->  *** NO SECTION COVERS IT ***" % (t, off))

print()
print("code section starts at guest 0x%08X (img_off %06X)" %
      (imgbase + secs[0][1], secs[0][1]) if secs else "")