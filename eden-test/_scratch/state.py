import io, os, re
from collections import Counter
RUNS = r"E:/AI/FH1_SWITCH/eden-test/runs"
run = sorted(d for d in os.listdir(RUNS) if d.startswith("vdata2"))[-1]
R = os.path.join(RUNS, run)
print("run:", run)

ce = os.path.join(R, "fh1_call_census.log")
txt = io.open(ce, encoding="utf-8", errors="replace").read().replace("\x00","")
# FN-WATCH
m = re.findall(r"FN-WATCH[^\n]*\n((?:  \S+.*\n)+)", txt)
if m:
    print("\n=== FN-WATCH (last block) ===")
    for ln in m[-1][0].rstrip().split("\n"):
        print("  " + ln)
# PC-SAMPLE
ps = re.findall(r"PC-SAMPLE entries=(\d+)", txt)
print("\n=== PC-SAMPLE: blocks=%d  first=%s  last=%s ===" % (len(ps), ps[0], ps[-1]))
# last ring
blocks=[]; cur=None
for ln in txt.split("\n"):
    if ln.startswith("PC-SAMPLE"):
        cur=[]; blocks.append(cur); continue
    if cur is not None:
        mm = re.match(r"\s+i=\d+\s+fn=(\S+)", ln)
        if mm: cur.append(mm.group(1))
if blocks:
    b = blocks[-1]
    print("\n=== last ring: %d entries, top functions ===" % len(b))
    for n,c in Counter(b).most_common(10):
        print("  %4d  %s" % (c, n))
# threads
cf = os.path.join(R, "fh1_crash.log")
if os.path.exists(cf):
    ct = io.open(cf, encoding="utf-8", errors="replace").read().replace("\x00","")
    th = re.findall(r"fh=(\w+) guest=(\w+) run lr=(\w+) r30=(\w+) r31=(\w+)", ct)
    print("\n=== threads (distinct states, all heartbeats) ===")
    for k,c in Counter(th).most_common(12):
        print("  x%-3d fh=%s guest=%s lr=%s r30=%s r31=%s" % (c, k[0],k[1],k[2],k[3],k[4]))
