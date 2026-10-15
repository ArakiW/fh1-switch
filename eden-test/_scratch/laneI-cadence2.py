import re, collections

f = r"E:/AI/FH1_SWITCH/eden-test/runs/fnwatch-20261007-150118/eden_log.RUN.txt"
lines = open(f, "r", errors="replace").read().splitlines()
pat = re.compile(r"\[ *([0-9.]+)\] HW\.Memory <Error> core/memory\.cpp:(\d+):operator\(\): Unmapped (\w+?)(\d+) @ 0x([0-9A-Fa-f]+)(?: = 0x([0-9A-Fa-f]+))?")

ev = []
for i, ln in enumerate(lines):
    m = pat.search(ln)
    if m:
        ev.append((float(m.group(1)), m.group(3) + m.group(4), int(m.group(5), 16),
                   int(m.group(6), 16) if m.group(6) else None, i))

print("events", len(ev))

# POSITIVE CONTROL for the claimed 0x20 reads
c = collections.Counter(a for _, _, a, _, _ in ev if a < 0x1000)
print("low addresses seen:", {hex(k): v for k, v in sorted(c.items())})
print("0x20 present?", c.get(0x20, 0), "  0x8:", c.get(0x8, 0), "  0x10:", c.get(0x10, 0))

# cadence of the BFF0 (=1) marker, which appears exactly 665 times each way
mark = [t for t, k, a, v, _ in ev if a == 0x21E0B3BFF0 and k == "Write64"]
d = [round(mark[i+1]-mark[i], 4) for i in range(len(mark)-1)]
print("\nBFF0 write markers:", len(mark))
if d:
    d2 = sorted(d)
    print("  gap min/med/mean/max:", d2[0], d2[len(d2)//2], round(sum(d)/len(d), 4), d2[-1])
    print("  first 12 gaps:", d[:12])

# what happened before t=21?
pre = [e for e in ev if e[0] < 21.0]
print("\nfaults before t=21:", len(pre))
ca = collections.Counter((hex(a), k) for _, k, a, _, _ in pre)
for kk, v in ca.most_common(15):
    print("   ", kk, v)
post = [e for e in ev if e[0] >= 21.0]
print("faults from t=21:", len(post))

# first fault line in file and its neighbours
if ev:
    i0 = ev[0][4]
    print("\nfirst fault line", ev[0][:4])
    for j in range(max(0, i0-6), i0+4):
        print("%6d %s" % (j, lines[j][:140]))