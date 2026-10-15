import os, re

RUNS = r"E:/AI/FH1_SWITCH/eden-test/runs"
dirs = sorted(d for d in os.listdir(RUNS) if d.startswith("watch54"))
RUN = os.path.join(RUNS, dirs[-1])
print("run:", RUN)

p = os.path.join(RUN, "fh1_call_census.log")
lines = open(p, "r", encoding="utf-8", errors="replace").read().split("\n")
idxs = [i for i, L in enumerate(lines) if "FN-WATCH cumulative" in L]
print("FN-WATCH blocks: %d" % len(idxs))

def parse(s):
    v = {}
    for L in lines[s:s+140]:
        m = re.match(r"\s+(sub_[0-9A-F]{8})\s+entries=(\d+)", L)
        if m:
            v[m.group(1)] = int(m.group(2))
        if "fn_watch_total" in L:
            v["_t"] = int(re.search(r"fn_watch_total=(\d+)", L).group(1)); break
    return v

first, last = parse(idxs[0]), parse(idxs[-1])

WATCH = ["sub_82CFCE88","sub_82CFCC28","sub_82CFCCA8","sub_82C06AD8","sub_82CFCED0",
         "sub_8240AC00","sub_824959D8","sub_824966B0","sub_82496708","sub_824967D8",
         "sub_8240A848","sub_8240A938","sub_82449608","sub_824E6E48",
         "sub_82C07068","sub_82C010A0","sub_82A7C890","sub_82A7D410"]

print("\n=== fnw54 rows: first block -> last block ===")
print("%-14s %10s %10s %10s" % ("name", "block0", "blockN", "delta"))
for n in WATCH:
    a, b = first.get(n, 0), last.get(n, 0)
    print("%-14s %10d %10d %+10d %s" % (n, a, b, b - a, "" if b else "  <== ZERO at the end"))

print("\n=== key controls ===")
for n in ("sub_829FD808","sub_8240A7E8","sub_82CC6478","sub_82465EC0","sub_82A81080"):
    print("  %-14s %d" % (n, last.get(n, 0)))
print("  fn_watch_total = %d (block0 was %d)" % (last.get("_t", 0), first.get("_t", 0)))

cp = os.path.join(RUN, "fh1_critsec.log")
if os.path.exists(cp):
    cs = [l for l in open(cp, "r", encoding="utf-8", errors="replace").read().split("\n") if l.strip()]
    print("\n=== critsec probe (%d lines), last line ===" % len(cs))
    print("  " + cs[-1][:190])
    blk = [l for l in cs if "BLOCKED" in l]
    print("  BLOCKED lines: %d" % len(blk))
    for l in blk[:3]:
        print("   " + l[:190])