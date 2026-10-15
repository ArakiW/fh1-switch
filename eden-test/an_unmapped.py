import re, collections, json, sys

LOG = r"E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\log\eden_log.txt"
rx_line = re.compile(r"^\[\s*([0-9.]+)\] HW\.Memory <Error> core/memory\.cpp:(\d+):operator\(\): Unmapped (Read|Write)(8|16|32|64) @ 0x([0-9A-Fa-f]+)(?: = 0x([0-9A-Fa-f]+))?\s*$")
rx_ts   = re.compile(r"^\[\s*([0-9.]+)\]")

events = []
total_lines = 0
unmapped_any = 0
with open(LOG, "r", encoding="utf-8", errors="replace") as f:
    for line in f:
        total_lines += 1
        line = line.rstrip("\n")
        m = rx_line.match(line)
        if m:
            unmapped_any += 1
            events.append((float(m.group(1)), int(m.group(2)), m.group(3), int(m.group(4)),
                           int(m.group(5), 16), int(m.group(6), 16) if m.group(6) else None))
        elif "Unmapped" in line:
            print("NONMATCHED_UNMAPPED:", line[:200], file=sys.stderr)

print("TOTAL_LINES", total_lines)
print("UNMAPPED_MATCHED", unmapped_any)
print("UNMAPPED_RAW_SUBSTRING", sum(1 for _ in ()) )
# raw count independent of regex
raw_read = raw_write = 0
with open(LOG, "r", encoding="utf-8", errors="replace") as f:
    for line in f:
        if "Unmapped Read" in line: raw_read += 1
        elif "Unmapped Write" in line: raw_write += 1
print("RAW_Read", raw_read, "RAW_Write", raw_write, "RAW_TOTAL", raw_read+raw_write)

# breakdown by op/width and line number
byop = collections.Counter((e[2], e[3]) for e in events)
print("BYOP", json.dumps({f"{a}{b}": c for (a,b),c in sorted(byop.items())}))
byln = collections.Counter(e[1] for e in events)
print("BY_LINENO", dict(byln))

# addrs
addrs = collections.Counter(e[4] for e in events)
print("DISTINCT_ADDRS", len(addrs))

# clustering with gap threshold
GAP = 0x1000
uniq = sorted(addrs)
clusters = []
cur_start = cur_end = uniq[0]
for a in uniq[1:]:
    if a - cur_end <= GAP:
        cur_end = a
    else:
        clusters.append((cur_start, cur_end))
        cur_start = cur_end = a
clusters.append((cur_start, cur_end))
print("N_CLUSTERS_GAP4K", len(clusters))
with open(r"E:\AI\FH1_SWITCH\eden-test\clusters.json","w") as g:
    json.dump(clusters, g)

for (lo, hi) in clusters:
    sel = [e for e in events if lo <= e[4] <= hi]
    r = sum(1 for e in sel if e[2]=="Read")
    w = len(sel)-r
    host = sum(1 for e in sel if (e[4] >> 32) != 0)
    vals = sorted(set(e[4] for e in sel))
    strides = sorted(set(vals[i+1]-vals[i] for i in range(len(vals)-1)))
    t0 = min(e[0] for e in sel); t1 = max(e[0] for e in sel)
    print("CLUSTER 0x%016X-0x%016X span=%d bytes accesses=%d R=%d W=%d host_hi=%d ndistinct=%d t=[%.3f,%.3f] strides=%s" % (
        lo, hi, hi-lo+1, len(sel), r, w, host, len(vals), t0, t1,
        [hex(s) for s in strides][:8] if strides else ["-"]))