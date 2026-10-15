import io, os, re, glob
from collections import Counter
GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
files = sorted(glob.glob(os.path.join(GEN, "pinyon_shift_recomp.*.cpp")))

lis   = re.compile(r"//\s*lis\s+(r\d+),(-?\d+).*?\n\s*ctx\.\1\.s64\s*=\s*([^;]+);", re.S)
addi  = re.compile(r"//\s*addi\s+(r\d+),(r\d+),(-?\d+).*?\n\s*ctx\.\1\.s64\s*=\s*ctx\.\2\.s64\s*\+\s*([^;]+);", re.S)
lis64 = re.compile(r"//\s*lis\s+(r\d+),(-?\d+)[^\n]*\n\s*ctx\.\1\.s64\s*=")
addi64= re.compile(r"//\s*addi\s+(r\d+),(r\d+),(-?\d+)[^\n]*\n\s*ctx\.\1\.s64\s*=\s*ctx\.\2\.s64\s*\+")

n_lis = n_addi = 0
lis_samples, addi_samples = [], []
for p in files:
    with io.open(p, encoding="utf-8", errors="replace") as f:
        t = f.read()
    for m in lis64.finditer(t):
        n_lis += 1
        if len(lis_samples) < 6:
            lis_samples.append(t[m.start():m.end()+1].replace("\n"," | "))
    for m in addi64.finditer(t):
        n_addi += 1
        if len(addi_samples) < 8:
            addi_samples.append(t[m.start():m.end()+1].replace("\n"," | "))

print("TOTAL with IN-FILE control 76502 (above)")
print()
print("lis  emitted as ctx.rN.s64  = %d" % n_lis)
print("addi emitted as ctx.rN.s64  = %d" % n_addi)
print()
print("--- lis samples (the base materialiser, this is where 0x21E0____ comes from) ---")
for s in lis_samples: print("   " + s)
print()
print("--- addi samples (address arithmetic) ---")
for s in addi_samples: print("   " + s)
print()
# what does a lis with a value that yields 0x21E0____ look like?
print("A `lis` producing 0x21E0____ needs immediate 0x21E0 = %d (= 8672)" % 0x21E0)
print("If the guest used that immediate, the 64-bit value would be 0x%016X, not 0x21E0_0000 alone."
      % ((0x21E0 << 16) & 0xFFFFFFFF))
