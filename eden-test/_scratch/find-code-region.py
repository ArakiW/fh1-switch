import struct

P = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
d = open(P, "rb").read()
N = len(d)
print("image", N, "bytes")

# 1) find where PPC code lives, by bl/bctr opcode density in 64 KiB windows.
W = 0x10000
best = []
for base in range(0, N, W):
    c = 0
    for o in range(base, min(base + W, N - 4), 4):
        if (d[o] >> 26) in (0x48, 0x4B):
            c += 1
    if c:
        best.append((c, base))
best.sort(reverse=True)
print()
print("top 12 windows by bl/bctr density (of %d words each):" % (W // 4))
tot = 0
for c, b in best[:12]:
    tot += c
    print("   file+0x%07X  bl/bctr = %d" % (b, c))
print("   (a real code window of 16384 words holds hundreds of branches)")

# 2) landmark: `lis r11,0x82A5` == 0x3D60A940, which begins sub_8255AE80
LAND = struct.pack(">I", (15 << 26) | (11 << 21) | 0x82A5 << 6)
print()
print("landmark word %s searching whole image ..." % LAND.hex().upper())
hits, i = [], d.find(LAND)
while i >= 0 and len(hits) < 60:
    hits.append(i); i = d.find(LAND, i + 1)
print("   occurrences: %d" % len(hits))
for h in hits[:20]:
    print("      file+0x%07X" % h)