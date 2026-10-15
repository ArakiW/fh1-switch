import struct

P = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
d = open(P, "rb").read()

# guest = file + DELTA, verified by Capstone decoding file 0x0800000 as guest 0x823E0000
DELTA = 0x823E0000 - 0x0800000
print("DELTA = %08X  (guest = file + DELTA)" % DELTA)

CODE_FILE_LO = 0x0800000
CODE_FILE_HI = 0x0800000 + 0xE0F59C     # REX_CODE_SIZE
print("code: file 0x%X..0x%X  (%.1f MB)"
      % (CODE_FILE_LO, CODE_FILE_HI, (CODE_FILE_HI - CODE_FILE_LO) / 1048576.0))

def find_bl(target):
    """PPC branch encoding, corrected twice on 2026-10-14:
        opcode  is bits 0..5   and 'bl' is opcode 18 (0x12), NOT 0x48
        LI      is bits 6..29, a 24-bit SIGNED halfword displacement,
                bit 30 = AA, bit 31 = LK
        target  = branch_address + LI * 4
      Earlier attempts used (w >> 26) == 0x48 -- which is neither the bit
      position nor the opcode value, and returned 0 for every target
      including a control with 210,160 observed calls."""
    out = []
    for fo in range(CODE_FILE_LO, CODE_FILE_HI - 4, 4):
        w, = struct.unpack_from(">I", d, fo)
        if (w & 0x3F) != 0x12:
            continue
        li = (w >> 6) & 0x00FFFFFF
        if li & 0x00800000:
            li -= 0x01000000
        a = fo + DELTA
        if ((a + li * 4) & 0xFFFFFFFF) == target:
            out.append(a)
    return out

TARGETS = [
    (0x82A81080, "CONTROL-1  实测被调 210,160 次"),
    (0x82CFC648, "CONTROL-2  实测被调 9,708 次"),
    (0x8255AE80, "TARGET  sub_8255AE80（做 INFINITE 等待的那个）"),
    (0x82A7C738, "TARGET  sub_82A7C738（静态初始化表执行器）"),
    (0x82A74820, "TARGET  sub_82A74820（生产者，10 处静态注册）"),
    (0x823E91C0, "TARGET  sub_823E91C0（薄等待包装）"),
]
for t, note in TARGETS:
    hits = find_bl(t)
    print()
    print("%08X  %s" % (t, note))
    print("   direct 'bl' call sites: %d" % len(hits))
    for a in hits[:25]:
        print("      caller guest %08X   (file+0x%07X)" % (a, a - DELTA))