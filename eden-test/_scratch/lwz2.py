import io, os, re, glob
GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
files = sorted(glob.glob(os.path.join(GEN, "pinyon_shift_recomp.*.cpp")))
with io.open(files[0], encoding="utf-8", errors="replace") as f:
    t = f.read()
print("file: %s  (%d bytes)" % (os.path.basename(files[0]), len(t)))
print("in-file control DEFINE_REX_FUNC = %d" % t.count("DEFINE_REX_FUNC"))
print()
ms = list(re.finditer(r"//\s*lwz\s+r\d+", t))
print("lwz in this file: %d\n" % len(ms))
for m in ms[:5]:
    s = m.start()
    print("---- around offset %d ----" % s)
    print(t[max(0,s-300):s+360])
    print()
