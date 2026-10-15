import io, os, re, glob
GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
files = sorted(glob.glob(os.path.join(GEN, "pinyon_shift_recomp.*.cpp")))
print("recomp TUs found: %d  (positive control: we can see them)" % len(files))

neg_base = re.compile(r"ctx\.r\d+\.s64\s*=\s*-\d+")
add64    = re.compile(r"ctx\.r\d+\.s64\s*=\s*ctx\.r\d+\.s64\s*\+")
trunc32  = re.compile(r"\b(?:static_cast<|reinterpret_cast<|)\s*(?:u?int32_t|u32)\s*>")
# a real truncation of a register field down to 32 bits would look like:
trunc_expr = re.compile(r"static_cast<u?int32_t>\s*\(\s*ctx\.r\d+\.s64\s*\)")

nb = ad = t32 = te = 0
both = 0
for p in files:
    with io.open(p, encoding="utf-8", errors="replace") as f:
        t = f.read()
    a = len(neg_base.findall(t)); b = len(add64.findall(t))
    c = len(trunc_expr.findall(t)); d = len(trunc32.findall(t))
    nb += a; ad += b; t32 += d; te += c
    if a and b: both += 1

print()
print("negative 64-bit base loads   : %d" % nb)
print("64-bit register adds         : %d" % ad)
print("explicit (u32) casts ANYWHERE: %d" % t32)
print("explicit truncation of ctx.rN.s64 -> u32/int32 : %d" % te)
print("files having BOTH a negative base and an add    : %d / %d" % (both, len(files)))
print()
print("CONCLUSION (to be checked against Lane I's numbers):")
print("  register arithmetic is 64-bit with NO narrowing, so a guest-register")
print("  value CAN hold a 38-bit address => '38 bits means not guest code' is FALSE.")
