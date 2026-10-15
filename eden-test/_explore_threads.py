import re, os, collections
B=r"E:\AI\FH1_SWITCH\eden-test\runs\hostptr-20261003-174548"
def rd(p):
    with open(p,"r",encoding="utf-8",errors="replace") as f: return f.read().splitlines()
C=rd(os.path.join(B,"fh1_crash.log"))
th=re.compile(r"F-handle=(\w+)\s+guest=(\w+)\s+run\s+lr=([0-9A-F]+)\s+r30=([0-9A-F]+)\s+r31=([0-9A-F]+)\s+disp=(\w+)\s+indir=(\w+)")
blocks=[];cur=None
for ln in C:
    if ln.startswith("THREADS (heartbeat):"):
        cur={"hb":len(blocks)+1,"t":[]};blocks.append(cur);continue
    m=th.search(ln)
    if m and cur is not None: cur["t"].append({"h":m.group(1),"g":m.group(2),"lr":m.group(3),"r30":m.group(4),"r31":m.group(5),"disp":m.group(6),"indir":m.group(7)})
print("THREADS blocks: %d"%len(blocks))
print("block thread-count histogram: %s"%dict(sorted(collections.Counter(len(b["t"]) for b in blocks).items())))
allh=collections.Counter(t["h"] for b in blocks for t in b["t"])
print("distinct F-handles ever seen: %d"%len(allh))
for h,c in sorted(allh.items()): print("   %s appears in %d blocks (first hb=%d)"%(h,c,next(b["hb"] for b in blocks if any(t["h"]==h for t in b["t"]))))
print()
for hb in (5,10,11,12,13,20,100,266):
    b=blocks[hb-1]
    print("== heartbeat %d : %d thread(s) =="%(hb,len(b["t"])))
    for t in b["t"]: print("   %s guest=%s lr=%s r30=%s r31=%s disp=%s indir=%s"%(t["h"],t["g"],t["lr"],t["r30"],t["r31"],t["disp"],t["indir"]))
print()
print("== LR movement per thread ==")
for h in sorted(allh):
    series=[(b["hb"],t["lr"],t["r30"],t["r31"]) for b in blocks for t in b["t"] if t["h"]==h]
    lastch=series[0][0]
    for i in range(1,len(series)):
        if series[i][1]!=series[i-1][1] or series[i][2]!=series[i-1][2] or series[i][3]!=series[i-1][3]: lastch=series[i][0]
    lrs=collections.Counter(x[1] for x in series)
    print("  %s : first_hb=%d last_hb=%d samples=%d LAST-CHANGE at hb=%d  distinct(lr,r30,r31) tuples=%d top=%s"%(h,series[0][0],series[-1][0],len(series),lastch,len({(a,b,c) for _,a,b,c in series}),lrs.most_common(3)))
print()
print("== is each thread's (lr,r30,r31) constant from hb12 to the end? ==")
for h in sorted(allh):
    s={b["hb"]:(t["lr"],t["r30"],t["r31"]) for b in blocks for t in b["t"] if t["h"]==h}
    sub={k:v for k,v in s.items() if k>=12}
    print("  %s : n=%d distinct=%d -> %s"%(h,len(sub),len(set(sub.values())),list(set(sub.values()))[:3]))
