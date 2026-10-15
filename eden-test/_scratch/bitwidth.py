vals = [0x21E0B3BFE0, 0x21E0B3C010, 0x21E0B3C018, 0x21E0B3C028, 0x2122850D20, 0x212288ABB0]
print("bit-width check (the load-bearing fact):")
for v in vals:
    bits = v.bit_length()
    fits32 = v <= 0xFFFFFFFF
    print("  0x%012X  bits=%2d  fits_u32=%-5s  (%.1f GB)" % (v, bits, fits32, v/2**30))
print()
lo, hi = 0x21E0B3BFE0, 0x21E0B3C028
print("fault span 0x%X..0x%X = %d bytes = %d 8-byte slots" % (lo, hi, hi-lo+1, (hi-lo+1)//8))
print()
# guest RAM ceiling
print("guest RAM ceiling = 0x9FFFFFFF (%d) ; every fault addr above it: %s"
      % (0x9FFFFFFF, all(v > 0x9FFFFFFF for v in vals)))
# deko3d band from the log
dk = [0x21084036F0, 0x2108404420, 0x2108414AC0, 0x2108414EC0, 0x2108432FA0]
print()
print("our deko3d host band: 0x%X .. 0x%X  (%.1f GB)" % (min(dk), max(dk), max(dk)/2**30))
print("fault band          : 0x%X .. 0x%X  (%.1f GB)" % (lo, hi, lo/2**30))
print("gap between them     : %.1f GB" % ((lo - max(dk))/2**30))
print()
print("VERDICT: a 32-bit PPC guest register CANNOT hold any of these.")
print("=> the faulting code is NOT recompiled guest code.")
print("=> it is our own aarch64 NRO host code, whose accesses Eden logs as Unmapped.")
