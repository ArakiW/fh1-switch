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
            return rp + (g - (IMG + va)), "%s+0x%X" % (nm, g - (IMG + va))
    return None, None

def rd(g):
    off, sec = g2f(g)
    if off is None or off + 4 > len(d):
        return None
    return struct.unpack_from(">I", d, off)[0]

def scan_table(lo, hi, target, label):
    n = (hi - lo) // 4
    hits, nz = [], 0
    for i in range(n):
        v = rd(lo + i * 4)
        if v is None:
            continue
        if v != 0:
            nz += 1
        if v == target and len(hits) < 25:
            hits.append(i)
    print("%s : %d words, %d non-zero" % (label, n, nz))
    print("   target %08X found at index %s" % (target, hits if hits else "NONE"))
    return hits

print("=== 1. index of sub_8255AE80 in the 46,568-entry static-init table ===")
idx = scan_table(0x831F0010, 0x8321D7B0, 0x8255AE80, "table2 0x831F0010..0x8321D7B0")

print()
print("=== 2. is sub_8255AE80 also in the small table 0x832A0AB0? ===")
scan_table(0x832A0AB0, 0x832A0AF8, 0x8255AE80, "table@0x832A0AB0 (12 words)")

print()
print("=== 3. where is sub_82A74820 in that same small table? ===")
scan_table(0x832A0AB0, 0x832A0AF8, 0x82A74820, "table@0x832A0AB0 (12 words)")

print()
print("=== 4. the .rdata record array around the two xrefs: walk it as records ===")
base = 0x8234E4A4
for k in range(12):
    g = base + k * 4
    v = rd(g)
    off, sec = g2f(g)
    extra = ""
    if v is not None and 0x82000000 <= v < 0x83620000:
        o2, s2 = g2f(v)
        extra = "  -> %s%s" % (s2, "" if o2 is not None else " (not file-backed)")
    print("   %08X  %08X%s" % (g, v, extra))

print()
print("=== 5. find every record pointer in .rdata that points at a 0x832Axxxx table ===")
lo, hi = IMG + 0x600, IMG + 0x600 + 0x366800
off0, _ = g2f(lo)
found = 0
for g in range(lo, hi, 4):
    v = rd(g)
    if v is None:
        continue
    if 0x832A0000 <= v < 0x832B0000:
        found += 1
        if found <= 20:
            o2, s2 = g2f(v)
            print("   %08X -> %08X  (%s)" % (g, v, s2))
print("   total .rdata words pointing into 0x832Axxxx: %d" % found)