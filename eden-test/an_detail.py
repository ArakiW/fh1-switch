import re, collections
LOG = r"E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\log\eden_log.txt"
rx = re.compile(r"^\[\s*([0-9.]+)\] HW\.Memory <Error> core/memory\.cpp:(\d+):operator\(\): Unmapped (Read|Write)(8|16|32|64) @ 0x([0-9A-Fa-f]+)(?: = 0x([0-9A-Fa-f]+))?\s*$")
ev=[]
for line in open(LOG,encoding="utf-8",errors="replace"):
    m=rx.match(line.rstrip("\n"))
    if m: ev.append((float(m.group(1)),m.group(3)+m.group(4),int(m.group(5),16), int(m.group(6),16) if m.group(6) else None))

print("=== per-address detail (all 33 distinct) ===")
cnt=collections.Counter(e[2] for e in ev)
ops=collections.defaultdict(collections.Counter)
vals=collections.defaultdict(collections.Counter)
for t,o,a,v in ev:
    ops[a][o]+=1
    if v is not None: vals[a][v]+=1
for a in sorted(cnt):
    o=ops[a]
    hosttag = "HOST(0x21..)" if (a>>32)!=0 and 0x21_0000_0000 <= a < 0x22_0000_0000 else ("view0" if 0x100000000<=a<0x140000000 else ("low" if a<0x100000 else "other"))
    print("0x%016X n=%-7d %-9s R/W mix: %s" % (a, cnt[a], hosttag, dict(o)))
    if vals[a]:
        top=", ".join("0x%X x%d"%(v,c) for v,c in vals[a].most_common(4))
        print("        written values: %s"%top)
print()
print("=== per-10s-bucket rate, cluster 0x21E9337xxx ===")
b=collections.Counter()
for t,o,a,v in ev:
    if 0x21E9337000 <= a <= 0x21E9339000:
        b[int(t//10)*10]+=1
for k in sorted(b): print("   t=%3d-%3ds : %d" % (k,k+10,b[k]))
print()
print("=== per-10s-bucket, cluster 0x0-0x58 (null) ===")
b2=collections.Counter()
for t,o,a,v in ev:
    if a < 0x100: b2[int(t//10)*10]+=1
for k in sorted(b2): print("   t=%3d-%3ds : %d" % (k,k+10,b2[k]))
print()
print("=== cluster 0x21FFCBxxxx detail window ===")
sel=[e for e in ev if 0x21FFC00000<=e[2]<0x21FFD00000]
print("span t=[%.3f,%.3f] duration=%.3fs n=%d"%(min(e[0] for e in sel),max(e[0] for e in sel),max(e[0] for e in sel)-min(e[0] for e in sel),len(sel)))
for a in sorted(set(e[2] for e in sel)):
    print("   0x%016X  n=%d"%(a,sum(1 for e in sel if e[2]==a)))