import re, collections
A=r"E:\AI\FH1_SWITCH\eden-test\runs\imptotals-20261003-163226\eden_log.RUN.txt"
B=r"E:\AI\FH1_SWITCH\eden-test\runs\hostptr-20261003-174548\eden_log.RUN.txt"
ts=re.compile(r"^\[\s*([0-9]+\.[0-9]+)\]"); un=re.compile(r"Unmapped\s+(?:Read|Write)(\d+)\s+@\s+0x([0-9A-Fa-f]+)")
for tag,p,step in (("A",A,30),("B",B,10)):
    L=open(p,"r",encoding="utf-8",errors="replace").read().splitlines()
    b=collections.defaultdict(collections.Counter)
    for ln in L:
        m=un.search(ln); mt=ts.match(ln)
        if not m or not mt: continue
        b[int(float(mt.group(1))//step)*step]["0x"+m.group(2)[:10]]+=1
    print("===== run %s : dominant fault address per %ds bucket ====="%(tag,step))
    for k in sorted(b):
        top=b[k].most_common(3)
        print("   t=%4ds  n=%6d  %s"%(k,sum(b[k].values()),"  ".join("%s x%d"%(a,c) for a,c in top)))
    print()
