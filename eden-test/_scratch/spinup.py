import io, os, re
RUNS = r"E:/AI/FH1_SWITCH/eden-test/runs"
run = sorted(d for d in os.listdir(RUNS) if d.startswith("spin47"))[-1]
p = os.path.join(RUNS, run, "fh1_call_census.log")
txt = io.open(p, encoding="utf-8", errors="replace").read().replace("\x00","")
blocks=[]; cur=None
for ln in txt.split("\n"):
    if ln.startswith("PC-SAMPLE"):
        cur=[]; blocks.append(cur); continue
    if cur is not None:
        m = re.match(r"\s+i=\d+\s+fn=(\S+)", ln)
        if m: cur.append(m.group(1))
print("run=%s  ring blocks=%d" % (run, len(blocks)))
STUB = re.compile(r"^__(save|rest)gprlr_")
def caller_of(fn):
    for bi,b in enumerate(blocks):
        for k,n in enumerate(b):
            if n==fn:
                for j in range(k-1,-1,-1):
                    if not STUB.match(b[j]): return b[j], bi, k, j
                return "(ring start)", bi, k, -1
    return None
print()
print("=== walk UP from the spin ===")
cur = "sub_82A81080"; seen=set()
for step in range(14):
    r = caller_of(cur)
    if not r:
        print("step %-2d %-16s : not in any ring block (entered before the retained window)" % (step, cur)); break
    c, bi, k, j = r
    print("step %-2d %-16s <- %-16s  (block %d idx %d)" % (step, cur, c, bi, k))
    if c in seen: print("   (loop)"); break
    seen.add(c); cur = c
print()
b = blocks[-1]
print("=== raw window around sub_82A81080 in the LAST ring ===")
hits=[k for k,n in enumerate(b) if n=="sub_82A81080"]
if hits:
    k=hits[0]; lo=max(0,k-14); hi=min(len(b),k+8)
    for j in range(lo,hi):
        print("   %s %s" % ("<<<" if j==k else "   ", b[j]))
