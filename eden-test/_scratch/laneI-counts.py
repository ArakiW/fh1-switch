import re, collections, sys

f = r"E:/AI/FH1_SWITCH/eden-test/runs/fnwatch-20261007-150118/eden_log.RUN.txt"
txt = open(f, "r", errors="replace").read()
lines = txt.splitlines()
print("total lines", len(lines))

pat = re.compile(r"Unmapped (Read64|Write64)\s+@\s+0x([0-9A-Fa-f]+)(?:\s*=\s*0x([0-9A-Fa-f]+))?")
band = re.compile(r"Unmapped (Read64|Write64)\s+@\s+0x([0-9A-Fa-f]+)")

addrs = collections.Counter()
kinds = collections.Counter()
band_hits = collections.Counter()
null_hits = collections.Counter()
total_fault = 0
matched = 0
for ln in lines:
    m = pat.search(ln)
    if not m:
        continue
    matched += 1
    a = int(m.group(2), 16)
    v = int(m.group(3), 16) if m.group(3) else None
    addrs[a] += 1
    kinds[m.group(1)] += 1
    total_fault += 1
    if 0x21E0B3BFE0 <= a <= 0x21E0B3C100:
        band_hits[a] += 1
    if a in (0x8, 0x10, 0x20):
        null_hits[a] += 1
    if v is not None and v >= 0x100000000:
        pass

print("matched fault lines", matched)
print("kinds", dict(kinds))
print("distinct addrs", len(addrs))
print("top 20 addrs:")
for a, c in addrs.most_common(20):
    print("  0x%016X %d" % (a, c))
print("band hits", sum(band_hits.values()), "distinct", len(band_hits))
for a in sorted(band_hits):
    print("  band 0x%016X %d" % (a, band_hits[a]))
print("null hits", {hex(k): v for k, v in null_hits.items()})
# widths
import statistics
ws = [a.bit_length() for a in addrs]
print("bitlen min/max", min(ws), max(ws))
print("addrs >= 2^32:", sum(1 for a in addrs if a >= 0x100000000), "of", len(addrs))