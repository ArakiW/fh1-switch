import re, collections
A=r"E:\AI\FH1_SWITCH\eden-test\runs\imptotals-20261003-163226\eden_log.RUN.txt"
ts=re.compile(r"^\[\s*([0-9]+\.[0-9]+)\]")
hits=[]
for ln in open(A,"r",encoding="utf-8",errors="replace"):
    if "file=/fh1_trace.log" in ln:
        m=ts.match(ln)
        if m: hits.append(float(m.group(1)))
print("run A /fh1_trace.log FS calls: n=%d"%len(hits))
print("  first=%.3f  last=%.3f"%(hits[0],hits[-1]))
c=collections.Counter(int(t//10)*10 for t in hits)
print("  per-10s buckets around the transition:")
for k in sorted(c):
    if 100<=k<=210: print("     eden t=%4d-%4ds : %d"%(k,k+10,c[k]))
# precise: gap detection
gaps=[(hits[i-1],hits[i],hits[i]-hits[i-1]) for i in range(1,len(hits)) if hits[i]-hits[i-1]>5]
print("  gaps >5 s (eden clock): %s"%[(round(a,2),round(b,2),round(d,1)) for a,b,d in gaps][:6])
big=[(hits[i-1],hits[i]) for i in range(1,len(hits)) if hits[i]-hits[i-1]>60]
print("  gaps >60 s: %s"%[(round(a,2),round(b,2)) for a,b in big][:5])
print("  count in last 60 s of log: %d"%sum(1 for t in hits if t>360))
