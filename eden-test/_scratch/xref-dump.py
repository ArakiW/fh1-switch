import struct

P = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
d = open(P, "rb").read()
IMG = 0x82000000

p = struct.unpack_from("<I", d, 0x3C)[0]
nsec, = struct.unpack_from("<H", d, p + 6)
optsz, = struct.unpack_from("<H", d, p + 20)
sectab = p + 24 + optsz
secs = []
for i in range(nsec):
    o = sectab + i * 40
    nm = "".join(c if 32 <= ord(c) < 127 else "." for c in d[o:o+8].rstrip(b"\0").decode("latin-1"))
    vs, va, rs, rp = struct.unpack_from("<IIII", d, o + 8)
    secs.append((nm, va, vs, rs, rp))

def g2f(g):
    for nm, va, vs, rs, rp in secs:
        if IMG + va <= g < IMG + va + rs:
            return rp + (g - (IMG + va))
    return None

REG = {}   # addr -> name, loaded lazily
def name(a):
    if a in REG:
        return REG[a]
    # read from the register table text? too slow here; just classify
    if 0x82A70000 <= a < 0x82A90000: return "(0x82A7xxxx)"
    if IMG <= a < IMG + 0x1620000: return "(data ptr)"
    return ""

def dump(g, lo, hi, label):
    off = g2f(g)
    print("--- %s : guest %08X .. %08X ---" % (label, g + lo * 4, g + hi * 4 - 4))
    if off is None:
        print("   not file-backed"); return
    for i in range(lo, hi):
        a = g + i * 4
        v, = struct.unpack_from(">I", d, off + i * 4)
        mark = ""
        if v == 0x832A0AB0: mark = "  <<< points at the ctor table"
        if v == 0x82A74820: mark = "  sub_82A74820"
        print("   %08X  %08X%s%s" % (a, v, (" " + name(v)) if name(v) else "", mark))
    print()

# pull real names out of the registration table, filtered to the neighbourhood
print("loading names near the two xrefs from pinyon_shift_register.cpp ...")
import io, re
REGFILE = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default/pinyon_shift_register.cpp"
SETFN = re.compile(r"SetFunction\(\s*(0x[0-9A-Fa-f]+)\s*,\s*([A-Za-z_][A-Za-z0-9_]*)\s*\)")
want_lo, want_hi = 0x8234E400, 0x8234E600
with io.open(REGFILE, "r", encoding="utf-8", errors="replace") as f:
    for line in f:
        m = SETFN.search(line)
        if m:
            a = int(m.group(1), 16)
            if want_lo <= a <= want_hi:
                REG[a] = m.group(2)
print("  loaded %d names in that window\n" % len(REG))

dump(0x8234E4BC, -6, 18, "xref #1 @ 0x8234E4BC")
dump(0x8234E4E0, -6, 18, "xref #2 @ 0x8234E4E0")