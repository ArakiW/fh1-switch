import io, os, re
RUNS = r"E:/AI/FH1_SWITCH/eden-test/runs"
run = sorted([d for d in os.listdir(RUNS) if d.startswith("vtbl")])[-1]
p = os.path.join(RUNS, run, "fh1_call_census.log")
lines = io.open(p, encoding="utf-8", errors="replace").read().replace("\x00","").splitlines()
# take the LAST ring block
i = None
for k in range(len(lines)-1, -1, -1):
    if lines[k].startswith("PC-SAMPLE"):
        i = k; break
seq = []
for ln in lines[i+1:]:
    m = re.match(r"\s+i=\d+\s+fn=(\S+)", ln)
    if not m: break
    seq.append(m.group(1))
print("run=%s  ring entries=%d" % (run, len(seq)))
hits = [k for k,n in enumerate(seq) if n == "sub_82465EC0"]
print("sub_82465EC0 occurrences in this ring: %d" % len(hits))
for h in hits:
    lo = max(0, h-6); hi = min(len(seq), h+4)
    print()
    print("  --- context around index %d ---" % h)
    for k in range(lo, hi):
        mark = " <<<" if k == h else ""
        print("   %4d  %s%s" % (k, seq[k], mark))
