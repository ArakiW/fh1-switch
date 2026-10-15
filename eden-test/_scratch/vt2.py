import io, os, re
from collections import Counter
RUNS = r"E:/AI/FH1_SWITCH/eden-test/runs"
run = sorted([d for d in os.listdir(RUNS) if d.startswith("vtbl")])[-1]
log = os.path.join(RUNS, run, "fh1_hostptr_scan.log")
lines = io.open(log, encoding="utf-8", errors="replace").read().replace("\x00","").splitlines()
row = re.compile(r"CODE-PTR seq=(\d+) target=([0-9A-F]+) found_at=([0-9A-F]+)")
rows = [(int(m.group(1)), m.group(2), int(m.group(3),16)) for ln in lines for m in [row.search(ln)] if m]
print("rows=%d  distinct targets=%d" % (len(rows), len(set(t for _,t,_ in rows))))
lo = min(a for _,_,a in rows); hi = max(a for _,_,a in rows)
print("found_at span: 0x%08X .. 0x%08X  (range0 = 0x82000000..0x82400000)" % (lo, hi))
print()
# the watched set
watch = {
 "82A74820":"job-queue producer  (the ONLY KeSetEvent for 0x833165A0)",
 "82A748A0":"  its entry #2","82A748AC":"  its entry #3","82A748D4":"  its entry #4","82A748E4":"  its entry #5",
 "82A746F8":"drainer thread entry (waits 0x833165A0)",
 "82A7A280":"other frozen thread",
 "82465EC0":"wait helper  <-- FN-WATCH POSITIVE CONTROL (entries=3)",
 "82CC6478":"35x244 critical-section init walk",
 "829FD808":"graphics bring-up top","82DCEC28":"fn-ptr hop into graphics chain",
}
cnt = Counter(t for _,t,_ in rows); where={}
for _,t,a in rows: where.setdefault(t,a)
hit=0
for k,note in watch.items():
    c=cnt.get(k,0)
    if c:
        hit+=1; print("  FOUND   %-10s x%-5d at 0x%08X   %s" % (k,c,where[k],note))
    else:
        print("  absent  %-10s                %s" % (k,note))
print()
print("verdict:", "at least one watched function IS in a function-pointer table" if hit else
      "none of the watched functions appear in any table within the scanned range")
