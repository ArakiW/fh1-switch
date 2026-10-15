import os, re

RUN = r"E:/AI/FH1_SWITCH/eden-test/runs/spin47-20261007-201948"
fp = os.path.join(RUN, "fh1_crash.log")
lines = open(fp, "r", encoding="utf-8", errors="replace").read().split("\n")
print("lines:", len(lines))

# every thread-state line looks like:  '<role> F-handle=... guest=... run lr=... r30=... r31=...
TH = re.compile(r"F-handle=([0-9A-F]+)\s+guest=([0-9A-F]+)\s+run\s+lr=([0-9A-F]+)\s+r30=([0-9A-F]+)\s+r31=([0-9A-F]+)")

snaps = []
for i, L in enumerate(lines):
    m = TH.search(L)
    if m:
        snaps.append((i + 1, m.groups()))

print("thread-state samples:", len(snaps))
print()
print("idx  line    handle   guest      lr        r30       r31")
prev = {}
for n, (ln, g) in enumerate(snaps):
    h, gu, lr, r30, r31 = g
    tag = ""
    if h in prev:
        p = prev[h]
        if p[2] != lr: tag += " LR:%s->%s" % (p[2], lr)
        if p[4] != r31: tag += " R31:%s->%s" % (p[4], r31)
    prev[h] = g
    print("%3d %6d  %s  %s  %s  %s  %s%s" % (n, ln, h, gu, lr, r30, r31, tag))

# distinct lr values seen
from collections import Counter
print()
print("distinct lr:", Counter(s[1][2] for s in snaps).most_common(20))