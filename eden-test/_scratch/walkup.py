import io, os, re
RUNS = r"E:/AI/FH1_SWITCH/eden-test/runs"
run = sorted([d for d in os.listdir(RUNS) if d.startswith("vtbl")])[-1]
p = os.path.join(RUNS, run, "fh1_call_census.log")
lines = io.open(p, encoding="utf-8", errors="replace").read().replace("\x00","").splitlines()
blocks=[]; cur=None
for ln in lines:
    if ln.startswith("PC-SAMPLE"):
        cur=[]; blocks.append(cur); continue
    if cur is not None:
        m = re.match(r"\s+i=\d+\s+fn=(\S+)", ln)
        if m: cur.append(m.group(1))

# Build the LONGEST ordered stream we have: the earliest block with a full ring is
# the earliest surviving window of execution. Blocks are consecutive snapshots of a
# rolling window, so block 0 holds the OLDEST surviving entries.
def show(fn, depth=1, maxhits=1):
    hits=[]
    for bi,b in enumerate(blocks):
        for k,n in enumerate(b):
            if n==fn: hits.append((bi,k))
    if not hits:
        print("  %-16s : NOT in any ring block" % fn); return False
    bi,k = hits[0]
    b = blocks[bi]
    lo=max(0,k-7); hi=min(len(b),k+3)
    print("  %-16s : block %d idx %d" % (fn, bi, k))
    for j in range(lo,hi):
        print("      %s %s" % ("<<<" if j==k else "   ", b[j]))
    return True

# The save/restore stubs (__savegprlr_N / __restgprlr_N) are NOT real functions --
# they are compiler-generated register-save helpers called from inside a function's
# prologue. So they must be SKIPPED when reading the caller chain.
STUB = re.compile(r"^__(save|rest)gprlr_")
def caller_of(fn):
    for bi,b in enumerate(blocks):
        for k,n in enumerate(b):
            if n==fn:
                for j in range(k-1,-1,-1):
                    if not STUB.match(b[j]):
                        return b[j], bi, k, j
                return "(ring start)", bi, k, -1
    return None

print("=== walk UP the call chain from sub_82465EC0 ===")
cur = "sub_82465EC0"
seen=set()
for step in range(12):
    r = caller_of(cur)
    if not r:
        print("step %-2d %-16s : not in any ring block (ran before the retained window)" % (step, cur)); break
    c, bi, k, j = r
    print("step %-2d %-16s <- %-16s   (block %d idx %d)" % (step, cur, c, bi, k))
    if c in seen:
        print("   (loop)"); break
    seen.add(c)
    cur = c
