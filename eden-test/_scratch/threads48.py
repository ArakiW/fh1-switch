import os, re, sys
from collections import Counter

RUN = sys.argv[1]
cr = open(os.path.join(RUN, "fh1_crash.log"), "r", encoding="utf-8", errors="replace").read().split("\n")
print("crash log lines:", len(cr))

TH = re.compile(r"F-handle=([0-9A-F]+)\s+guest=([0-9A-F]+)\s+run\s+lr=([0-9A-F]+)\s+r30=([0-9A-F]+)\s+r31=([0-9A-F]+)")
snaps = [(i+1, m.groups()) for i, L in enumerate(cr) for m in [TH.search(L)] if m]
print("samples:", len(snaps))

byhandle = {}
for n, (ln, g) in enumerate(snaps):
    byhandle.setdefault(g[0], []).append((n, ln, g))

for h, ss in sorted(byhandle.items()):
    lrs = Counter(s[2][2] for s in ss)
    print("\n=== handle %s : %d samples ===" % (h, len(ss)))
    print("  distinct lr: %d ; top: %s" % (len(lrs), lrs.most_common(6)))
    print("  FIRST 5:")
    for n, ln, g in ss[:5]:
        print("    #%-3d line%-5d lr=%s r30=%s r31=%s" % (n, ln, g[2], g[3], g[4]))
    print("  LAST 8:")
    for n, ln, g in ss[-8:]:
        print("    #%-3d line%-5d lr=%s r30=%s r31=%s" % (n, ln, g[2], g[3], g[4]))

print("\n=== STUCK-STRUCT / wait markers ===")
for i, L in enumerate(cr):
    if "STUCK" in L or "waits" in L.lower() or "the object the guest waits on" in L:
        print("  %5d| %s" % (i+1, L[:150]))