import re, os, sys

RUNS = r"E:/AI/FH1_SWITCH/eden-test/runs"
SRC = r"E:/AI/FH1_SWITCH/projects/nro-slimming/src/fh1_switch_main_extdata.cpp"

tag = sys.argv[1]
p = os.path.join(RUNS, tag, "fh1_call_census.log")
if not os.path.exists(p):
    sys.exit("%s : NO LOG" % tag)

src = open(SRC, "r", encoding="latin-1").read()
i = src.find("static constexpr FnWatch kFnWatch[] = {")
j = src.find("};", i)
order = [m.group(1) for m in
         re.finditer(r'\{\s*"(sub_[0-9A-Fa-f]+)"\s*,\s*"((?:[^"\\]|\\.)*)"\s*\}', src[i:j])]

lines = open(p, "r", encoding="latin-1", errors="replace").read().split("\n")
hdr = [k for k, L in enumerate(lines) if L.startswith("FN-WATCH cumulative")]
rowpat = re.compile(r'^\s{2}(sub_[0-9A-Fa-f]+)\s+entries=(\d+)\s?(.*)$')
totpat = re.compile(r'^\s{2}fn_watch_total=(\d+)')

def parse(start):
    rows = []
    for k in range(start + 1, min(start + 400, len(lines))):
        m = rowpat.match(lines[k])
        if m:
            rows.append((m.group(1), int(m.group(2)), m.group(3).strip()))
        if totpat.match(lines[k]):
            return rows, lines[k].strip()
    return rows, "?"

last_rows, last_tot = parse(hdr[-1])
print("run %s   blocks=%d" % (tag, len(hdr)))
print("LAST block (log line %d):  %s\n" % (hdr[-1] + 1, last_tot))

# emission order == kFnWatch order; first occurrence of a duplicated name is live
seen = {}
live_tot = 0
for idx, (name, h, note) in enumerate(last_rows):
    if name in seen:
        print("  [DEAD row idx %d] %-14s entries=%-8d %s" % (idx, name, h, note))
        continue
    seen[name] = idx
    live_tot += h

print("  --- rows in emission order; only non-zero live rows get a detail line ---")
for idx, (name, h, note) in enumerate(last_rows):
    if name in seen and seen[name] != idx:
        continue
    if h == 0 and idx % 1 == 0 and h == 0:
        pass
    flag = "  " if h else "  ."
    print("  %s idx %2d %-14s entries=%-8d %s" % (flag, idx, name, h, note))

print("\n  live-row sum (excludes 3 shadowed dead rows) = %d ; reported total = %s"
      % (live_tot, last_tot.split("=")[1].split()[0]))

# time series of the specific chain
KEY = ("sub_82A72890", "sub_8255AE10", "sub_82C00E50", "sub_82474F98", "sub_82A72E80")
print("\n  chain time series (per block, first-occurrence wins):")
print("    %-8s %s" % ("tot", "  ".join("%-11s" % k[4:] for k in KEY)))
for bi, h in enumerate(hdr):
    rows, tot = parse(h)
    got = {}
    for name, cnt, _ in rows:
        if name not in got:
            got[name] = cnt
    print("    %-8s %s" % (tot.split("=")[1].split()[0],
                           "  ".join("%-11s" % got.get(k, "-") for k in KEY)))
