import struct

P = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
d = open(P, "rb").read()
IMG = 0x82000000

p = struct.unpack_from("<I", d, 0x3C)[0]
nsec, = struct.unpack_from("<H", d, p + 6)
optsz, = struct.unpack_from("<H", d, p + 20)
sectab = p + 24 + optsz
secs = []
for i in range(nsec):
    o = sectab + i * 40
    nm = "".join(c if 32 <= ord(c) < 127 else "." for c in d[o:o+8].rstrip(b"\0").decode("latin-1"))
    vs, va, rs, rp = struct.unpack_from("<IIII", d, o + 8)
    secs.append((nm, va, vs, rs, rp))

text = [s for s in secs if s[0] == ".text"][0]
nm, va, vs, rs, rp = text
code_lo = IMG + va
code_hi = code_lo + rs
print(".text: guest %08X .. %08X  (%d bytes)" % (code_lo, code_hi, rs))

def g2f(g):
    for n2, v2, s2, r2, p2 in secs:
        if IMG + v2 <= g < IMG + v2 + r2:
            return p2 + (g - (IMG + v2))
    return None

def find_bl(target):
    """PPC 'bl' (opcode 18) has a signed 26-bit word displacement relative to the
    branch instruction's own address.  Encoding: (0x48 << 26) | (disp & 0x03FFFFFC)."""
    out = []
    off0 = g2f(code_lo)
    n = rs // 4
    for i in range(n):
        fo = off0 + i * 4
        if fo + 4 > len(d):
            break
        w, = struct.unpack_from(">I", d, fo)
        if (w >> 26) != 0x48:          # primary opcode 18 == 0b10010
            continue
        imm = w & 0x03FFFFFC
        if imm & 0x02000000:
            imm -= 0x04000000
        a = code_lo + i * 4
        t = (a + imm) & 0xFFFFFFFF
        if t == target:
            out.append(a)
    return out

TARGETS = {
    # POSITIVE CONTROLS -- these are called far too often for a real xref to miss.
    0x82A81080: "CONTROL-1 sub_82A81080 (210160 calls per the run log)",
    0x82A83318: "CONTROL-2 sub_82A83318 (62820 calls)",
    0x82CFC648: "CONTROL-3 sub_82CFC648 (9708 calls)",
    0x8255AE80: "TARGET sub_8255AE80  (the one doing the INFINITE wait)",
    0x82A7C738: "TARGET sub_82A7C738  (the static-init table walker)",
    0x82A74820: "TARGET sub_82A74820  (producer, 10 static registrations)",
    0x823E91C0: "TARGET sub_823E91C0  (thin wait wrapper)",
}
for t, note in TARGETS.items():
    hits = find_bl(t)
    print()
    print("%08X  %s" % (t, note))
    print("   direct 'bl' call sites in .text: %d" % len(hits))
    for a in hits[:20]:
        print("      caller at guest %08X" % a)