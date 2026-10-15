import io, os, re
RUNS = r"E:/AI/FH1_SWITCH/eden-test/runs"
run = sorted([d for d in os.listdir(RUNS) if d.startswith("vtbl")])[-1]
p = os.path.join(RUNS, run, "fh1_call_census.log")
lines = io.open(p, encoding="utf-8", errors="replace").read().replace("\x00","").splitlines()
blocks = []; cur=None
for ln in lines:
    if ln.startswith("PC-SAMPLE"):
        cur=[]; blocks.append(cur); continue
    if cur is not None:
        m = re.match(r"\s+i=\d+\s+fn=(\S+)", ln)
        if m: cur.append(m.group(1))
print("run=%s  ring blocks=%d" % (run, len(blocks)))
tot=0; idxs=[]
for bi,b in enumerate(blocks):
    for k,n in enumerate(b):
        if n == "sub_82465EC0":
            tot+=1; idxs.append((bi,k))
            lo=max(0,k-5); hi=min(len(b),k+3)
            print()
            print("=== block %d index %d ===" % (bi,k))
            for j in range(lo,hi):
                print("   %s %s" % ("<<<" if j==k else "   ", b[j]))
print()
print("total occurrences across all ring blocks: %d  (FN-WATCH cumulative says 3)" % tot)
