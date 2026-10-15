import re, collections
A=r"E:\AI\FH1_SWITCH\eden-test\runs\imptotals-20261003-163226\eden_log.RUN.txt"
B=r"E:\AI\FH1_SWITCH\eden-test\runs\hostptr-20261003-174548\eden_log.RUN.txt"
ts=re.compile(r"^\[\s*([0-9]+\.[0-9]+)\]"); f=re.compile(r"file=([^\s,]+)")
def files(p):
    L=open(p,"r",encoding="utf-8",errors="replace").read().splitlines()
    first={}; cnt=collections.Counter(); trace=collections.Counter()
    for ln in L:
        m=f.search(ln)
        if not m: continue
        n=m.group(1); cnt[n]+=1
        mt=ts.match(ln)
        if mt:
            t=float(mt.group(1))
            if n not in first: first[n]=t
            if n=="/fh1_trace.log": trace[int(t//30)*30]+=1
    return first,cnt,trace
fa,ca,ta=files(A); fb,cb,tb=files(B)
print("== /fh1_trace.log stat/write calls per 30s bucket ==")
for b in sorted(set(ta)|set(tb)):
    print("   t=%3d-%3ds   A=%5d   B=%5d"%(b,b+30,ta.get(b,0),tb.get(b,0)))
print()
sa,sb=set(fa),set(fb)
print("files ONLY in A (%d): %s"%(len(sa-sb),sorted(sa-sb)[:14]))
print("files ONLY in B (%d): %s"%(len(sb-sa),sorted(sb-sa)[:14]))
print("A last file opened: %s @ t=%.3f"%(max(fa,key=lambda k:fa[k]),max(fa.values())))
print("B last file opened: %s @ t=%.3f"%(max(fb,key=lambda k:fb[k]),max(fb.values())))
print("A opened any .pvs ? %s"%[n for n in sa if n.endswith(".pvs")][:5])
print("B opened any .pvs ? %s"%[n for n in sb if n.endswith(".pvs")][:5])
# last 12 files in each, by first_t
print("A last 12 files by first_t: %s"%[(n,round(fa[n],2)) for n in sorted(fa,key=lambda k:fa[k])[-12:]])
print("B last 12 files by first_t: %s"%[(n,round(fb[n],2)) for n in sorted(fb,key=lambda k:fb[k])[-12:]])
