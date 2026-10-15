import struct
P = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
d = open(P, "rb").read()

# lwz r11, 4(r3):  opcode 32, rD=11, rA=3, d=4
w = (32 << 26) | (11 << 21) | (3 << 16) | 4
pat = struct.pack(">I", w)
print("landmark lwz r11,4(r3) = %s" % pat.hex().upper())

hits, i = [], d.find(pat)
while i >= 0 and len(hits) < 50:
    hits.append(i); i = d.find(pat, i + 1)
print("occurrences: %d" % len(hits))
for fo in hits:
    print("   file+0x%07X   implied DELTA if this is sub_823E0000: %08X"
          % (fo, (0x823E0000 - fo) & 0xFFFFFFFF))

# second landmark: clrlwi r9,r4,16  =  rlwinm r9,r4,0,16,31
w2 = (21 << 26) | (0 << 21) | (9 << 16) | (4 << 11) | (16 << 6) | (31 << 1) | 0
w2 = (21 << 26) | (9 << 16) | (4 << 11) | (16 << 6) | (31 << 1)
p2 = struct.pack(">I", w2)
print()
print("landmark clrlwi r9,r4,16 = %s  occurrences: %d" % (p2.hex().upper(), d.count(p2)))
j = d.find(p2)
while j >= 0:
    print("   file+0x%07X" % j)
    j = d.find(p2, j + 1)