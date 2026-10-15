import struct, collections

P = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
d = open(P, "rb").read()

# .text: VirtAddr 0x3E0000, RawPtr 0x3D6800, RawSize 0xE0E800
rp, va, rs = 0x3D6800, 0x3E0000, 0xE0E800
base = 0x82000000
lo = base + va

cnt = collections.Counter()
n = rs // 4
for i in range(n):
    o = rp + i * 4
    if o + 4 > len(d):
        break
    w, = struct.unpack_from(">I", d, o)
    cnt[w >> 26] += 1

print("total words scanned:", n)
print("top primary opcodes (bits 31..26):")
for op, c in cnt.most_common(12):
    print("   0x%02X  x%d" % (op, c))

print()
print("0x48 (bl) count      :", cnt.get(0x48, 0))
print("0x4B (bctr/bctr)    :", cnt.get(0x4B, 0))
print("0x18 (b)            :", cnt.get(0x18, 0))
print("0x40 (bne-ish)      :", cnt.get(0x40, 0))

# byte-swap sanity: does the image look word-swapped?
print()
print("=== is .text word-byte-swapped? compare two interpretations ===")
o = rp + 0x1000
be = [struct.unpack_from(">I", d, o + k*4)[0] for k in range(4)]
sw = [struct.unpack_from(">I", d, o + k*4)[0] for k in range(4)]
sw = [struct.unpack_from(">I", b"\x00\x00\x00\x00", 0)[0]] * 0
for k in range(4):
    b4 = d[o+k*4:o+k*4+4]
    print("   %08X  as-BE=%08X  byteswapped=%08X"
          % (lo + 0x1000 + k*4, struct.unpack(">I", b4)[0], struct.unpack(">I", b4[::-1])[0]))