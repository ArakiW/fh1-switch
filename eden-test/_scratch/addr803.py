import os, re, sys

GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated"
MODS = ("default", "xmedia", "speech")

# 0x83C30000 - 2044 = ?   and - 2043
BASE = (-31966 & 0xFFFF) << 16
print("lis -31966 -> 0x%08X (sign-extended 0x%08X)" % (BASE, BASE - (1 << 32) if BASE >> 31 else BASE))
print("r30 - 2044 = 0x%08X   (spin flag, lbz)" % (BASE - 2044))
print("r31 - 2043 = 0x%08X   (store r24)" % (BASE - 2043))
print("r11 CAS    = 0x%08X   (sub_823ED888 atomic inc)" % (((-31954 & 0xFFFF) << 16) + 4708))
print()

pat = re.compile(r'83[Cc]2[Ff]80[0-4]')
alt = re.compile(r'-31966|0x83C2F80')

for mod in MODS:
    d = os.path.join(GEN, mod)
    for fn in sorted(os.listdir(d)):
        if not (fn.startswith("pinyon_shift_recomp.") and fn.endswith(".cpp")):
            continue
        p = os.path.join(d, fn)
        lines = open(p, "r", encoding="latin-1").read().split("\n")
        for i, L in enumerate(lines):
            if pat.search(L) or alt.search(L):
                print("%s/%s:%d| %s" % (mod, fn, i + 1, L.strip()[:150]))
