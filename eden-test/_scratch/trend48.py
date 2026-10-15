import os, re, sys

RUN = r"E:/AI/FH1_SWITCH/eden-test/runs/fnw48-20261007-210956"
fp = os.path.join(RUN, "fh1_call_census.log")
lines = open(fp, "r", encoding="utf-8", errors="replace").read().split("\n")

idxs = [i for i, L in enumerate(lines) if "FN-WATCH cumulative" in L]
NAMES = ["sub_8240A7E8", "sub_8240AC00", "sub_82CC6478",
         "sub_82CFC648", "sub_82A81080",
         "sub_82C02CB8", "sub_82E4DFE0", "sub_824CEE68",
         "sub_82A746F8", "sub_82A74820", "sub_82465EC0", "sub_829FD808"]

def parse(s):
    v = {}
    for L in lines[s:s+120]:
        m = re.match(r"\s+(sub_[0-9A-F]{8})\s+entries=(\d+)", L)
        if m:
            v[m.group(1)] = int(m.group(2))
        if "fn_watch_total" in L:
            v["_t"] = int(re.search(r"fn_watch_total=(\d+)", L).group(1))
            break
    return v

prev = parse(idxs[0])
print("blocks: %d" % len(idxs))
print()
hdr = "blk  total   " + "".join(n.replace("sub_", "")[-7:].rjust(8) for n in NAMES)
print(hdr)
rows = []
for bi, s in enumerate(idxs):
    v = parse(s)
    rows.append(v)
    if bi % 3 and bi != len(idxs) - 1:
        continue
    print("%3d %7d " % (bi, v.get("_t", -1))
          + "".join(str(v.get(n, 0)).rjust(8) for n in NAMES))

print()
print("=== per-block deltas over the LAST 12 blocks (is it still churning?) ===")
last = rows[-1]
for k in ["_t"] + NAMES:
    d = last.get(k, 0) - rows[-13].get(k, 0)
    print("  %-16s +%d" % ("total" if k == "_t" else k, d))

print()
print("=== first vs last block, absolute ===")
f0 = rows[0]
for n in NAMES:
    print("  %-16s %8d -> %8d" % (n, f0.get(n, 0), last.get(n, 0)))