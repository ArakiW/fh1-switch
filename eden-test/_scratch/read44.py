import io, os, re
RUNS = r"E:/AI/FH1_SWITCH/eden-test/runs"
run = sorted(d for d in os.listdir(RUNS) if d.startswith("fnw44"))[-1]
p = os.path.join(RUNS, run, "fh1_call_census.log")
txt = io.open(p, encoding="utf-8", errors="replace").read().replace("\x00","")
print("run:", run)
blocks = re.findall(r"FN-WATCH cumulative entries[^\n]*\n((?:  \S+.*\n)+)", txt)
if not blocks:
    print("FN-WATCH absent"); raise SystemExit(2)
rows = {}
for ln in blocks[-1][0].rstrip().split("\n"):
    m = re.match(r"\s+(\S+)\s+entries=(\d+)\s+(.*)", ln)
    if m: rows[m.group(1)] = (int(m.group(2)), m.group(3))
print("rows in last FN-WATCH block: %d" % len(rows))
print()
print("=== POSITIVE CONTROL (must be non-zero) ===")
for k in ("sub_82465EC0",):
    v = rows.get(k)
    print("  %-16s entries=%-8s  %s" % (k, v[0] if v else "ABSENT", v[1] if v else ""))
print()
print("=== the 13-function cycle (entries>0 means it ran) ===")
cyc = ["sub_8240AC00","sub_8240AA48","sub_8240A9D8","sub_8240ACB0","sub_8240A7E8",
       "sub_82410630","sub_8240A2F0","sub_82C02CB8","sub_824CEE68","sub_824CA238",
       "sub_824C1608","sub_82E4DFE0","sub_82C0F6C0"]
for k in cyc:
    v = rows.get(k)
    print("  %-16s entries=%-8s  %s" % (k, v[0] if v else "ABSENT-ROW", v[1] if v else ""))
print()
print("=== their bl targets ===")
for k in ["sub_82CC6478","sub_82470CB0","sub_823E8440","sub_8247BDC8","sub_82C59350",
          "sub_82C02AF8","sub_82CF6920","sub_82A7E6B0","sub_82CBC650","sub_82CBE598",
          "sub_82CBB0D0","sub_830ECF20","sub_82A7FE00","sub_823FD208","sub_82A90538",
          "sub_82CBC470","sub_82CC5F48"]:
    v = rows.get(k)
    if v and v[0] > 0: print("  RAN    %-16s entries=%-8d %s" % (k, v[0], v[1]))
    else: print("  zero   %-16s entries=%s" % (k, v[0] if v else "n/a"))
print()
nz = sorted([(n, v[0]) for n, v in rows.items() if v[0] == 0], key=lambda t: t[0])
print("rows with entries==0: %d of %d" % (len(nz), len(rows)))
