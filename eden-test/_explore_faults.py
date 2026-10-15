import re, os, collections
RUNS={"A(imptotals-163226)":r"E:\AI\FH1_SWITCH\eden-test\runs\imptotals-20261003-163226\eden_log.RUN.txt",
      "B(hostptr-174548)":r"E:\AI\FH1_SWITCH\eden-test\runs\hostptr-20261003-174548\eden_log.RUN.txt"}
ts=re.compile(r"^\[\s*([0-9]+\.[0-9]+)\]")
un=re.compile(r"Unmapped\s+(Read|Write)(\d+)\s+@\s+0x([0-9A-Fa-f]+)(?:\s*=\s*(0x[0-9A-Fa-f]+))?")
for tag,p in RUNS.items():
    L=open(p,"r",encoding="utf-8",errors="replace").read().splitlines()
    t0=t1=None; fault=0; buckets=collections.Counter(); addrs=collections.Counter(); kinds=collections.Counter()
    nonfault=collections.Counter(); first_fault_ts=None; last_fault_ts=None
    for ln in L:
        m=ts.match(ln)
        if not m: continue
        t=float(m.group(1))
        if t0 is None: t0=t
        t1=t
        if "Unmapped" in ln:
            mu=un.search(ln)
            if mu:
                fault+=1; buckets[int(t//30)*30]+=1; addrs["0x"+mu.group(3)]+=1; kinds[mu.group(1)+mu.group(2)]+=1
                if first_fault_ts is None: first_fault_ts=t
                last_fault_ts=t
        else:
            mm=re.match(r"^\[\s*[0-9.]+\]\s+([\w.]+)\s+<(\w+)>",ln)
            if mm: nonfault[mm.group(1)+"/"+mm.group(2)]+=1
    span=t1-t0
    print("===== %s ====="%tag)
    print("  file lines=%d  emulated ts span=%.3f -> %.3f  (span %.3f s)"%(len(L),t0,t1,span))
    print("  total Unmapped faults=%d  rate=%.2f /s over span"%(fault,fault/span))
    print("  first fault ts=%s  last fault ts=%s"%(first_fault_ts,last_fault_ts))
    print("  bucket(30s) counts:")
    for b in sorted(buckets): print("     t=%3d-%3ds : %6d  (%.1f/s)"%(b,b+30,buckets[b],buckets[b]/30.0))
    print("  top fault kinds: %s"%dict(kinds.most_common(6)))
    print("  top fault addresses: %s"%dict(addrs.most_common(8)))
    print("  non-HW.Memory log lines by category/level: %s"%dict(nonfault.most_common(10)))
    print()
