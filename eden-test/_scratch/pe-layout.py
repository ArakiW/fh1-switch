import os, struct, sys

# Find the XEX / default image that the guest runs from.
ROOTS = [r"E:/AI/FH1_SWITCH", r"E:/AI/FH1_SWITCH/eden-test", r"E:/AI/FH1_SWITCH/.local"]
cands = []
for root in ROOTS:
    for dp, dn, fn in os.walk(root):
        dn[:] = [d for d in dn if d not in (".git", "node_modules", "runs")]
        for f in fn:
            lf = f.lower()
            if lf.endswith(".xex"):
                cands.append(os.path.join(dp, f))
        if len(cands) > 40:
            break

print("xex candidates:", len(cands))
for c in cands[:20]:
    print("  %12d  %s" % (os.path.getsize(c), c))

if not cands:
    sys.exit("no xex found")

# Prefer the one named default.xex
cands.sort(key=lambda p: (0 if os.path.basename(p).lower() == "default.xex" else 1,
                          -os.path.getsize(p)))
path = cands[0]
print("\nusing:", path)

data = open(path, "rb").read()
# XEX header: magic 'XENO' at 0, then base/kernel/etc, PE header offset at 0x104
if data[:4] != b"XENO":
    # might be a decrypted/default PE
    pe_off = None
    for i in range(0, min(len(data), 0x400), 4):
        if data[i:i+4] == b"PE\0\0":
            pe_off = i
            break
    print("no XENO magic; PE sig at", hex(pe_off) if pe_off else None)
else:
    pe_off = struct.unpack_from("<I", data, 0x104)[0]
    print("XENO ok, PE header offset:", hex(pe_off))

if pe_off is None:
    sys.exit("cannot find PE")

sig, = struct.unpack_from("<I", data, pe_off)
machine, nsec, _, _, _, optsize, _ = struct.unpack_from("<HHIIIHH", data, pe_off + 4)
print("machine=%04X nsec=%d optsize=%d" % (machine, nsec, optsize))
opt = pe_off + 24
magic, = struct.unpack_from("<H", data, opt)
print("optional magic=%04X" % magic)
imgbase, = struct.unpack_from("<I", data, opt + 28)
print("ImageBase=%08X" % imgbase)

sec = opt + optsize
print("\nSections (guest addr = ImageBase + VirtualAddress):")
print("  %-10s %-10s %-10s %-10s %-10s" % ("name", "VirtSize", "VirtAddr", "RawSize", "RawPtr"))
sections = []
for i in range(nsec):
    o = sec + i * 40
    nm = data[o:o+8].rstrip(b"\0").decode("latin-1")
    vsize, vaddr, rsize, rptr = struct.unpack_from("<IIII", data, o + 8)
    sections.append((nm, vaddr, vsize, rsize, rptr))
    print("  %-10s %08X   %08X   %08X   %08X" % (nm, vsize, vaddr, rsize, rptr))

print("\n=== WHAT IS AT THE ADDRESSES THE GUEST IS READING (r31) ===")
targets = [0x82005F11, 0x82005F48, 0x82005FA1, 0x820060A1, 0x8200628E]
for t in targets:
    off = t - imgbase
    hit = None
    for nm, vaddr, vsize, rsize, rptr in sections:
        if vaddr <= off < vaddr + max(vsize, rsize):
            hit = (nm, off - vaddr)
            break
    if hit:
        nm, insec = hit
        foff = rptr + insec
        chunk = data[foff:foff+24]
        print("  %08X  img_off=%06X  in %-8s +%06X  bytes=%s  %r" %
              (t, off, nm, insec, chunk[:16].hex(), chunk))
    else:
        print("  %08X  img_off=%06X  (no section covers this)" % (t, off))