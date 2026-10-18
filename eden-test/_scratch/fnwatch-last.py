import re, sys, os

LOG = r"E:/AI/FH1_SWITCH/eden-test/runs/fnw56-20261017-174604/fh1_call_census.log"
SRC = r"E:/AI/FH1_SWITCH/projects/nro-slimming/src/fh1_switch_main_extdata.cpp"

# rebuild the live/dead map exactly as fh1_pc_sample's first-match-wins does
src = open(SRC, "r", encoding="latin-1").read()
i = src.find("static constexpr FnWatch kFnWatch[] = {")
j = src.find("};", i)
rows = []
for m in re.finditer(r'\{\s*"(sub_[0-9A-Fa-f]+)"\s*,\s*"((?:[^"\\]|\\.)*)"\s*\}', src[i:j]):
    rows.append(m.group(1))
first = {}
dead = set()
for idx, n in enumerate(rows):
    if n in first:
        dead.add(idx)
    else:
        first[n] = idx

lines = open(LOG, "r", encoding="latin-1", errors="replace").read().split("\n")
hdr = [k for k, L in enumerate(lines) if L.startswith("FN-WATCH cumulative")]
print("FN-WATCH report blocks found: %d  (header lines: %s)" % (len(hdr), hdr[:20]))

if not hdr:
    sys.exit(0)

start = hdr[-1]
# block runs until the fn_watch_total line
end = start
for k in range(start, min(start + 400, len(lines))):
    if lines[k].startswith("  fn_watch_total"):
        end = k
        break

print("\nusing LAST block, lines %d..%d\n" % (start + 1, end + 1))

rowpat = re.compile(r'^\s{2}(sub_[0-9A-Fa-f]+)\s+entries=(\d+)\s?(.*)$')
got = {}
for k in range(start + 1, end):
    m = rowpat.match(lines[k])
    if m:
        got.setdefault(m.group(1), []).append((k + 1, int(m.group(2)), m.group(3).strip()))

print("=== rows with NON-ZERO entries (last block) ===")
for name, occ in got.items():
    for ln, h, note in occ:
        if h:
            print("  line %5d  %-14s entries=%-8d %s" % (ln, name, h, note))

print()
print("=== duplicate-name rows: live vs dead, both printed ===")
for name, occ in got.items():
    if len(occ) > 1 or name in {rows[d] for d in dead}:
        print("  %s  (kFnWatch indices: %s)" % (name, [idx for idx, n in enumerate(rows) if n == name]))
        for ln, h, note in occ:
            idx = [q for q, n in enumerate(rows) if n == name]
            tag = "DEAD" if len(idx) > 1 and occ.index((ln, h, note)) > 0 else "live"
            print("     [%s] log line %5d entries=%-8d %s" % (tag, ln, h, note))

print()
print("=== the suspects, last block ===")
for name in ("sub_8240AC00", "sub_82A7E6B0", "sub_82CBC650", "sub_824843E8",
             "sub_823ED888", "sub_824839E8", "sub_8255AE10", "sub_82C00E50",
             "sub_82474F98", "sub_82A72890", "sub_82CBB0D0", "sub_82CBE598"):
    occ = got.get(name, [])
    if not occ:
        print("  %-14s  <NOT IN LAST BLOCK>" % name)
    for occ_i, (ln, h, note) in enumerate(occ):
        tag = "DEAD" if occ_i > 0 else "live"
        print("  [%s] %-14s entries=%-8d %s" % (tag, name, h, note))

print()
print("  " + lines[end].strip())
