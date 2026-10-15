import re
p=r"E:\AI\FH1_SWITCH\eden-test\runs\hostptr-20261003-174548\fh1_trace.log"
L=open(p,"r",encoding="utf-8",errors="replace").read().splitlines()
al=[(i,int(re.search(r"alive (\d+) s",ln).group(1))) for i,ln in enumerate(L) if ln.strip().startswith("alive")]
idx=[i for i,ln in enumerate(L) if not ln.strip().startswith("alive") and ln.strip()]
last=idx[-1]
prev=max([a for a in al if a[0]<last], key=lambda x:x[0])
nxt=min([a for a in al if a[0]>last], key=lambda x:x[0])
print("last non-'alive' line: #%d  %s"%(last+1,L[last].strip()))
print("  bracketed by: alive %d s (line %d)  ->  alive %d s (line %d)"%(prev[1],prev[0]+1,nxt[1],nxt[0]+1))
print("  => last real guest activity occurred during guest second ~%d"%(nxt[1] if nxt[1]-prev[1]==1 else prev[1]))
print()
print("non-'alive' lines per guest second (last 20 s with any):")
import collections
c=collections.Counter()
for i in idx:
    a=[x for x in al if x[0]<i]
    if a: c[a[-1][1]]+=1
ks=sorted(c)
print("   seconds present: %d (from alive %d to alive %d)"%(len(ks),ks[0],ks[-1]))
for k in ks[-20:]: print("     guest s=%3d : %d real log lines"%(k,c[k]))
print()
print("guest seconds with ZERO real log lines after the freeze: %d"%(ks[-1]-ks[0]+1-len(ks)))
