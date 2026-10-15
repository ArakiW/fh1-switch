import struct
P = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
d = open(P, "rb").read()
N = len(d)
DELTA = 0x82000000          # verified by the lwz r11,4(r3) landmark at file 0x3E0000

def g2f(g):
    o = g - DELTA
    return o if 0 <= o + 4 <= N else None

def rd(g):
    o = g2f(g)
    return struct.unpack_from(">I", d, o)[0] if o is not None else None

def scan(lo_g, hi_g, target, label):
    a, b = g2f(lo_g), g2f(hi_g)
    hits, nz = [], 0
    for o in range(a, b - 4, 4):
        v, = struct.unpack_from(">I", d, o)
        if v: nz += 1
        if v == target and len(hits) < 30: hits.append(lo_g + (o - a))
    print("%s: %d words, %d non-zero ; %08X at %s"
          % (label, (b - a)//4, nz, target, [hex(x) for x in hits] if hits else "NONE"))
    return hits

print("=== the 46,568-word walk table at guest 0x831F0010 ===")
scan(0x831F0010, 0x8321D7B0, 0x8255AE80, "walk table")
scan(0x831F0010, 0x8321D7B0, 0x82A7C738, "walk table")
scan(0x831F0010, 0x8321D7B0, 0x82A74820, "walk table")

print()
print("=== the small table: file 0x12968B4 -> guest %08X ===" % (0x12968B4 + DELTA))
T = 0x12968B4 + DELTA
for i in range(-2, 20):
    g = T + i*4
    o = g2f(g)
    if o is None:
        print("   %08X  (out of file)" % g); continue
    v, = struct.unpack_from(">I", d, o)
    mk = ""
    if v == 0x82A74820: mk = "  <== sub_82A74820"
    elif v == 0x82A737B8: mk = "  <== sub_82A737B8"
    elif 0x82A70000 <= v < 0x82A90000: mk = "  (0x82A7xxxx)"
    print("   %08X (file+0x%07X)  %08X%s" % (g, o, v, mk))

print()
print("=== who points at that small table? (guest %08X) ===" % T)
pat = struct.pack(">I", T)
i = d.find(pat); n = 0
while i >= 0 and n < 20:
    g = i + DELTA
    print("   guest %08X  (file+0x%07X)" % (g, i)); n += 1
    i = d.find(pat, i + 1)