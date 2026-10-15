import re, collections
A=r"E:\AI\FH1_SWITCH\eden-test\runs\imptotals-20261003-163226\eden_log.RUN.txt"
B=r"E:\AI\FH1_SWITCH\eden-test\runs\hostptr-20261003-174548\eden_log.RUN.txt"
ts=re.compile(r"^\[\s*([0-9]+\.[0-9]+)\]")
f=re.compile(r"file=([^\s,]+)")
for tag,p in (("A",A),("B",B)):
    L=open(p,"r",encoding="utf-8",errors="replace").read().splitlines()
    c=collections.Counter(); first={}
    for ln in L:
        m=f.search(ln)
        if not m: continue
        n=m.group(1); c[n]+=1
        mt=ts.match(ln)
        if n not in first and mt: first[n]=float(mt.group(1))
    print("===== run %s : Service.FS 'file=' tokens : %d distinct, %d total ====="%(tag,len(c),sum(c.values())))
    for n,k in c.most_common(18):
        print("   %6d  first_t=%-9.3f  %s"%(k,first.get(n,-1),n))
    print("   mentions of guest own logs: imports=%d trace=%d crash=%d hostptr=%d deko3d=%d"%(
        sum(k for n,k in c.items() if "imports" in n), sum(k for n,k in c.items() if "trace" in n),
        sum(k for n,k in c.items() if "crash" in n), sum(k for n,k in c.items() if "hostptr" in n),
        sum(k for n,k in c.items() if "deko3d" in n)))
    print()
