import re, collections
A=r"E:\AI\FH1_SWITCH\eden-test\runs\imptotals-20261003-163226\eden_log.RUN.txt"
B=r"E:\AI\FH1_SWITCH\eden-test\runs\hostptr-20261003-174548\eden_log.RUN.txt"
ts=re.compile(r"^\[\s*([0-9]+\.[0-9]+)\]")
def load(p): return open(p,"r",encoding="utf-8",errors="replace").read().splitlines()
for tag,p in (("B",B),):
    L=load(p); per=collections.defaultdict(collections.Counter)
    for ln in L:
        m=ts.match(ln)
        if not m: continue
        s=int(float(m.group(1)))
        k="FAULT" if "Unmapped" in ln else re.match(r"^\[\s*[0-9.]+\]\s+([\w.]+)",ln).group(1)
        per[s][k]+=1
    print("== run B eden log: per-second line categories (sec: totals) ==")
    for s in sorted(per):
        c=per[s]; print("  t=%3ds  total=%4d  %s"%(s,sum(c.values()),dict(c)))
