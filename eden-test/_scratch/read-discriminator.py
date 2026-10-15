import os, re, sys

RUN = sys.argv[1] if len(sys.argv) > 1 else r"E:/AI/FH1_SWITCH/eden-test/runs"
if os.path.isdir(RUN) and not RUN.endswith(".log"):
    dirs = [d for d in os.listdir(RUN) if os.path.isdir(os.path.join(RUN, d))]
    dirs.sort(key=lambda s: os.path.getmtime(os.path.join(RUN, s)))
    RUN = os.path.join(RUN, dirs[-1])
print("run dir:", RUN)

fp = os.path.join(RUN, "fh1_call_census.log")
if not os.path.exists(fp):
    sys.exit("no census log in " + RUN)
lines = open(fp, "r", encoding="utf-8", errors="replace").read().split("\n")

idxs = [i for i, L in enumerate(lines) if "FN-WATCH cumulative" in L]
print("FN-WATCH blocks: %d" % len(idxs))

WATCH_ORDER = [
    "sub_82A81080", "sub_82A810A0", "sub_82A83318",
    "sub_82CFC648", "sub_82D78578", "sub_82C01D80",
    "sub_82C06AD8", "sub_82CFCED0", "sub_82CFC5E0",
    "sub_82A81100", "sub_82A83330",
    "sub_829AFAD8", "sub_8273A798", "sub_829B1370",
    "sub_82CC6478", "sub_8240A7E8", "sub_82465EC0",
    "sub_829FD808", "sub_829EE7B8",
]

def parse_block(s):
    vals = {}
    for L in lines[s:s+120]:
        m = re.match(r"\s+(sub_[0-9A-F]{8})\s+entries=(\d+)", L)
        if m:
            vals[m.group(1)] = int(m.group(2))
        if "fn_watch_total" in L:
            vals["_total"] = int(re.search(r"fn_watch_total=(\d+)", L).group(1))
            break
    return vals

print()
print("=== LAST BLOCK (full, only non-zero rows + the fnw48 set) ===")
last = parse_block(idxs[-1])
for L in lines[idxs[-1]:idxs[-1]+120]:
    if "entries=" in L:
        print("  " + L[:180])
    if "fn_watch_total" in L:
        print("  " + L.strip())
        break

print()
print("=== DISCRIMINATOR: sub_82CFC648 vs sub_82A81080 ===")
a80 = last.get("sub_82A81080", 0)
cfc = last.get("sub_82CFC648", 0)
print("  sub_82A81080 = %d" % a80)
print("  sub_82CFC648 = %d" % cfc)
if cfc == 0:
    print("  *** ZERO: probe produced nothing -- treat as a broken instrument, not a result ***")
elif cfc < a80 / 4:
    print("  => %d << %d : it LOOPS INSIDE sub_82CFC648 (%.1f map ops per call)"
          % (cfc, a80, a80 / cfc))
elif cfc <= a80 * 2:
    print("  => %d ~= %d : ~%.1f map op(s) per call; problem is in the CALLER"
          % (cfc, a80, a80 / cfc))
else:
    print("  => %d > %d : most calls exit before the map (%.2f map ops per call)"
          % (cfc, a80, a80 / cfc))

print()
print("=== TREND (fnw48 rows only, every 8th block) ===")
print("blk  " + "".join(n.replace("sub_", "")[-6:].rjust(8) for n in WATCH_ORDER))
for bi, s in enumerate(idxs):
    if bi % 8 and bi != len(idxs) - 1:
        continue
    v = parse_block(s)
    print("%3d  " % bi + "".join(str(v.get(n, "-")).rjust(8) for n in WATCH_ORDER))