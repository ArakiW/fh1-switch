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

def g2f(g):
    for nm, va, vs, rs, rp in secs:
        if IMG + va <= g < IMG + va + rs:
            return rp + (g - (IMG + va))
    return None

def region(g, n):
    off = g2f(g)
    if off is None:
        print("  %08X : not file-backed" % g); return
    for i in range(n):
        a = g + i * 4
        v, = struct.unpack_from(">I", d, off + i * 4)
        mark = ""
        if v == 0x82A74820: mark = "  <== sub_82A74820"
        elif v == 0x82A737B8: mark = "  <== sub_82A737B8"
        elif 0x82A70000 <= v < 0x82A90000: mark = "  (0x82A7xxxx)"
        elif 0x80000000 <= v < 0x84000000: mark = "  (guest ptr)"
        print("   %08X  %08X%s" % (a, v, mark))

print("=== the registration table: guest 0x832A0A80 .. +32 words ===")
region(0x832A0A80, 32)

print()
print("=== who points AT this table? ===")
for t in (0x832A0AB4, 0x832A0AB8, 0x832A0A80, 0x832A0AB0):
    pat = struct.pack(">I", t)
    hits, i = [], d.find(pat)
    while i >= 0 and len(hits) < 20:
        hits.append(i); i = d.find(pat, i + 1)
    print("  %08X : %d hit(s)" % (t, len(hits)))
    for h in hits[:10]:
        for nm, va, vs, rs, rp in secs:
            if rp <= h < rp + rs:
                print("      %s + 0x%X  (guest %08X)" % (nm, h - rp, IMG + va + (h - rp)))
                break

print()
print("=== is guest 0x832A0AB4 inside the FILE-BACKED part of .data? ===")
for nm, va, vs, rs, rp in secs:
    if nm == ".data":
        gs = IMG + va
        print("  .data  guest %08X..%08X  VirtSize=0x%X" % (gs, gs + vs, vs))
        print("  file-backed: guest %08X..%08X  RawSize=0x%X" % (gs, gs + rs, rs))
        k = 0x832A0AB4 - gs
        print("  target offset in .data = 0x%X ; RawSize = 0x%X -> %s"
              % (k, rs, "FILE-BACKED" if k < rs else "ZERO-FILLED"))