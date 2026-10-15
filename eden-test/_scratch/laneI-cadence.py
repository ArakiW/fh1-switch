import re, collections

f = r"E:/AI/FH1_SWITCH/eden-test/runs/fnwatch-20261007-150118/eden_log.RUN.txt"
lines = open(f, "r", errors="replace").read().splitlines()
pat = re.compile(r"\[ *([0-9.]+)\] HW\.Memory <Error> core/memory\.cpp:(\d+):operator\(\): Unmapped (\w+)(?:8|16|32|64) @ 0x([0-9A-Fa-f]+)(?: = 0x([0-9A-Fa-f]+))?")

kinds = collections.Counter()
first_t = None
events = []  # (t, kind, addr, val)
for ln in lines:
    m = pat.search(ln)
    if not m:
        continue
    t = float(m.group(1))
    if first_t is None:
        first_t = t
    addr = int(m.group(4), 16)
    val = int(m.group(5), 16) if m.group(5) else None
    kinds[(m.group(3), m.group(2))] += 1
    events.append((t, m.group(3), addr, val))

print("fault events", len(events), "first t", first_t, "last t", events[-1][0])
print("by (kind,memline):")
for k, c in kinds.most_common():
    print("   ", k, c)

# Values written to BFE0 that are guest-handle shaped / host shaped
bv = collections.Counter()
for t, k, a, v in events:
    if a == 0x21E0B3BFE0 and v is not None:
        if 0xF8000000 <= v <= 0xF8FFFFFF:
            bv["handle:%08X" % v] += 1
        elif v >= 0x100000000:
            bv["hostptr"] += 1
        elif v < 0x10000:
            bv["small:%d" % v] += 1
        else:
            bv["guest:%08X" % v] += 1
print("\nBFE0 write classes:")
for k, c in bv.most_common(20):
    print("   ", k, c)

# cadence: bucket the BFE0 hits per 0.1s
print("\nBFE0 events per 0.5 s bucket (first 40):")
b = collections.Counter()
for t, k, a, v in events:
    if 0x21E0B3BF00 <= a <= 0x21E0B3C100:
        b[round(t * 2) / 2] += 1
for tb in sorted(b)[:40]:
    print("   %8.1f  %d" % (tb, b[tb]))
print("buckets total", len(b))
gaps = []
prev = None
for tb in sorted(b):
    if prev is not None:
        gaps.append(tb - prev)
    prev = tb
if gaps:
    print("bucket gap min/med/max", min(gaps), sorted(gaps)[len(gaps)//2], max(gaps))