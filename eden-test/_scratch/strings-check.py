import re
P = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
d = open(P, "rb").read()
print("size", len(d))

for needle in (b"Forza", b"forza", b"Xbox", b"xex", b".xds", b".fev", b"default.xex",
               b"HDMI", b"XDK", b"\\Device", b"Physics"):
    c = d.count(needle)
    print("  %-14s x%d" % (needle.decode("latin-1"), c))

print()
print("=== sample long ASCII runs (>=12 chars) ===")
runs = re.findall(rb"[\x20-\x7E]{12,}", d)
print("total runs:", len(runs))
seen = set()
shown = 0
for r in runs:
    s = r[:70].decode("latin-1")
    k = s[:24]
    if k in seen:
        continue
    seen.add(k)
    print("   " + s)
    shown += 1
    if shown >= 22:
        break