import re, collections

f = r"E:/AI/FH1_SWITCH/eden-test/runs/fnwatch-20261007-150118/eden_log.RUN.txt"
lines = open(f, "r", errors="replace").read().splitlines()
ts = re.compile(r"\[ *([0-9.]+)\]")

fs = collections.Counter()
for ln in lines:
    if "GetFileTimeStampRaw" in ln:
        m = ts.search(ln)
        if m:
            fs[round(float(m.group(1)))] += 1

buckets = sorted(fs)
print("GetFileTimeStampRaw seconds:", len(buckets), "first", buckets[0], "last", buckets[-1])
print("per-second rate, every 5s:")
for t in range(0, 105, 5):
    v = sum(fs.get(t+i, 0) for i in range(5))
    print("  %3d-%3d  %5d" % (t, t+5, v))

# fault rate per second
fp = re.compile(r"Unmapped (?:Read|Write)\d+ @")
fl = collections.Counter()
for ln in lines:
    if "HW.Memory" in ln and "Unmapped" in ln:
        m = ts.search(ln)
        if m:
            fl[round(float(m.group(1)))] += 1
print("\nfaults per second:")
for t in range(15, 105, 5):
    v = sum(fl.get(t+i, 0) for i in range(5))
    print("  %3d-%3d  %5d" % (t, t+5, v))

# ratio
print("\nratio faults/fs-warnings per 5s bucket:")
for t in range(15, 105, 5):
    a = sum(fl.get(t+i,0) for i in range(5))
    b = sum(fs.get(t+i,0) for i in range(5))
    print("  %3d-%3d  faults=%5d fs=%5d  ratio=%.2f" % (t, t+5, a, b, (a/b if b else 0)))