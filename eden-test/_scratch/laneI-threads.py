import re, collections

base = r"E:/AI/FH1_SWITCH/eden-test/runs/fnwatch-20261007-150118/"
cl = open(base + "fh1_crash.log", errors="replace").read().splitlines()

# count threads per THREADS( beat
beats = []
cur = None
for l in cl:
    if l.startswith("THREADS ("):
        cur = []
        beats.append(cur)
    elif cur is not None:
        if re.match(r"^  '", l):
            cur.append(l)
print("beats:", len(beats))
tc = collections.Counter(len(b) for b in beats)
print("threads-per-beat histogram:", sorted(tc.items()))
print("last beat's threads:")
for l in beats[-1][:20]:
    print("   ", l[:130])

names = collections.Counter()
for b in beats:
    for l in b:
        m = re.search(r"^  '([^']*)'", l)
        if m:
            names[m.group(1)] += 1
print("\ndistinct thread names:", dict(names))

print("\nARITHMETIC CHECK")
print("  beats=%d  fault-cycles=665  -> cycles/beat = %.2f" % (len(beats), 665/len(beats)))
print("  threads in final beat = %d" % len(beats[-1]))