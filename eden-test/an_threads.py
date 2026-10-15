import re, collections
C = r"E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\sdmc\fh1_crash.log"
raw = open(C, encoding="utf-8", errors="replace").read().split("\n")
print("total lines:", len(raw))
print("=== first 12 lines ===")
for l in raw[:12]: print("   ", l[:170])
print("=== last 12 lines ===")
for l in raw[-12:]: print("   ", l[:170])

rx_thr = re.compile(r"F-handle=(F800[0-9A-Fa-f]{4})\s+guest=([0-9A-Fa-f]+)\s+run lr=([0-9A-Fa-f]+)\s+r30=([0-9A-Fa-f]+)\s+r31=([0-9A-Fa-f]+)")
rx_stk = re.compile(r"STACK (F800[0-9A-Fa-f]{4}) sp=([0-9A-Fa-f]+): (.*)$")
rx_w   = re.compile(r"\[([0-9A-Fa-f]+)\]=([0-9A-Fa-f]+)")

# split into heartbeat blocks
blocks=[]; cur=None
hb=0
for l in raw:
    s=l.rstrip()
    if s.strip()=="THREADS (heartbeat):":
        cur=[]; blocks.append(cur); hb+=1
    elif cur is not None and (rx_thr.search(s) or rx_stk.search(s)):
        cur.append(s)
    else:
        if s.strip() and cur is not None and not rx_thr.search(s) and not rx_stk.search(s):
            pass
print()
print("heartbeat blocks:", len(blocks))
counts=collections.Counter()
for b in blocks:
    ids=[rx_thr.search(x).group(1) for x in b if rx_thr.search(x)]
    counts[tuple(sorted(set(ids)))]+=1
for k,v in counts.most_common():
    print("  census signature n=%d appears %d time(s): %s" % (len(k), v, ",".join(k)))
print()
print("per-heartbeat counts (first 20):", [sum(1 for x in b if rx_thr.search(x)) for b in blocks[:20]])
print("per-heartbeat counts (last 20):", [sum(1 for x in b if rx_thr.search(x)) for b in blocks[-20:]])
seq=[sum(1 for x in b if rx_thr.search(x)) for b in blocks]
print("count changes at block index:", [(i,seq[i-1],seq[i]) for i in range(1,len(seq)) if seq[i]!=seq[i-1]] or "NONE")
print("distinct count values:", sorted(set(seq)))

# all threads ever seen + last lr/stack
last={}
for i,b in enumerate(blocks):
    for x in b:
        m=rx_thr.search(x)
        if m:
            last[m.group(1)]=(i, m.group(2), m.group(3), m.group(4), m.group(5))
print()
print("=== threads ever present, with LAST-seen heartbeat index and registers ===")
for h in sorted(last):
    i,g,lr,r30,r31 = last[h]
    print("  %s  lastHB=%d guest=%s lr=%s r30=%s r31=%s" % (h,i,g,lr,r30,r31))
print()
print("=== last 40 stack words observed per thread ===")
tail=collections.defaultdict(list)
for b in blocks:
    for x in b:
        m=rx_stk.search(x)
        if m:
            for a,v in rx_w.findall(m.group(3)):
                tail[m.group(1)].append((int(a,16), v))
for h in sorted(tail):
    print("  ", h)
    print("     ", " ".join("%s=%s"%(a,v) for a,v in tail[h][-40:]))