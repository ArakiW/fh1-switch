IMAGE_BASE = 0x82000000
CODE_BASE = 0x823E0000
CODE_END = CODE_BASE + 0xE0F59C      # 0x831EF59C
IMAGE_END = IMAGE_BASE + 0x1620000    # 0x83620000

def u32(v):
    return v & 0xFFFFFFFF

def s32(v):
    v &= 0xFFFFFFFF
    return v - (1 << 32) if v & 0x80000000 else v

def show(tag, base_s64, off):
    a = u32(base_s64 + off)
    s = s32(a)
    if CODE_BASE <= a < CODE_END:
        region = "CODE"
    elif IMAGE_BASE <= a < IMAGE_END:
        region = "image non-code (pre-code data)"
    else:
        region = "outside the image"
    print("  %-34s raw=%08X  signed=%11d  img_off=%06X  %s"
          % (tag, a, s, a - IMAGE_BASE, region))
    return a

print("=== sub_8255AE80 (the hanging constructor) ===")
r11 = -2094137344
r10 = -2113798144
r11b = -2108293120
print("lis r11,-31954 -> r11 = %d  (0x%08X)" % (r11, u32(r11)))
print("lis r10,-32254 -> r10 = %d  (0x%08X)" % (r10, u32(r10)))
print("lis r11,-32170 -> r11 = %d  (0x%08X)" % (r11b, u32(r11b)))
print()
r31 = show("r31 = r11 + 25680   (obj used by steps 1-4)", r11, 25680)
r4a = show("r4  = r10 - 10908   (step 1 arg)", r10, -10908)
r4b = show("r4  = r11 - 20976   (step 4 arg)", r11b, -20976)
r3h = show("r3  = r11 + 25604   (HANDLE FIELD)", r11, 25604)
print()
print("handle field 0x%08X ; object 0x%08X ; they differ by %d bytes"
      % (r3h, r31, r31 - r3h))
print("step-4 arg 0x%08X ; handle field 0x%08X ; differ by %d"
      % (r4b, r3h, r3h - r4b))

print()
print("=== sub_82A7C738 (the ctor-table runner) ===")
b1 = -2113077248
show("guard global (r11 + 32500)", b1, 32500)
t1a = show("table 1 lo = r10 = r11 - 10316", b1, -10316)
t1b = show("table 1 hi = r30 = r11 - 10300", b1, -10300)
b2 = -31966 << 16
b2 = -2094923776
t2a = show("table 2 lo = r10 = r11(-31969) + 16", -2095120384, 16)
t2b = show("table 2 hi = r30 = r11 - 10320", b2, -10320)
print()
print("table 1: %d bytes = %d entries" % (t1b - t1a, (t1b - t1a) // 4))
print("table 2: %d bytes = %d entries" % (t2b - t2a, (t2b - t2a) // 4))