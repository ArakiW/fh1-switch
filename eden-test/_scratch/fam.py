import io, os, re
from collections import Counter
RUNS = r"E:/AI/FH1_SWITCH/eden-test/runs"
run = sorted([d for d in os.listdir(RUNS) if d.startswith("vtbl")])[-1]
log = os.path.join(RUNS, run, "fh1_hostptr_scan.log")
lines = io.open(log, encoding="utf-8", errors="replace").read().replace("\x00","").splitlines()
row = re.compile(r"CODE-PTR seq=(\d+) target=([0-9A-F]+) found_at=([0-9A-F]+)")
pairs = [(int(m.group(2),16), int(m.group(3),16)) for ln in lines for m in [row.search(ln)] if m]
uniq = sorted(set(pairs))
print("distinct (target, found_at) pairs = %d" % len(uniq))
tgts = sorted(set(t for t,_ in uniq))
print("distinct target addresses        = %d" % len(tgts))
print()
def bucket(a): return (a >> 16) & 0xFFFF
c = Counter(bucket(t) for t in tgts)
print("targets by 64 KB bucket (top 20):")
for b,n in c.most_common(20):
    print("   0x%04Xxxxx  %4d   %s" % (b, n, "  <== the 0x82A7 worker family" if b==0x82A7 else ("  <== 0x82A6" if b==0x82A6 else "")))
print()
fam = [t for t in tgts if (t>>16)&0xFFFF in (0x82A6,0x82A7,0x82A8)]
print("0x82A6/82A7/82A8 family members found: %d" % len(fam))
for t in fam[:20]: print("   0x%08X" % t)
if not fam:
    print("   (none)")
