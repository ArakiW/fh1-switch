import re, os, collections, sys
B = r"E:\AI\FH1_SWITCH\eden-test\runs\hostptr-20261003-174548"
def rd(p):
    with open(p, "r", encoding="utf-8", errors="replace") as f:
        return f.read().splitlines()

# ---------- Q1/Q2/Q6 : fh1_imports.log ----------
L = rd(os.path.join(B, "fh1_imports.log"))
hdr_re = re.compile(r"^IMPORTS total=(\d+) tail \(([^)]*)\):")
imp_re = re.compile(r"^\s*IMP\s+(\S+)\s*$")
tot_re = re.compile(r"^IMPORT-TOTALS seq=(\d+) total=(\d+) names=(\d+)")
tc_re  = re.compile(r"^\s*TOTAL\s+(\d+)\s+(\S+)\s*$")

dumps = []   # (hdr_idx, total, label, [entries])
tblocks = [] # (seq, total, names, {name: count})
cur = None; curt = None
for i, ln in enumerate(L):
    m = hdr_re.match(ln)
    if m:
        cur = {"idx": len(dumps) + 1, "total": int(m.group(1)), "label": m.group(2), "e": []}
        dumps.append(cur); continue
    m = imp_re.match(ln)
    if m and cur is not None:
        cur["e"].append(m.group(1)); continue
    m = tot_re.match(ln)
    if m:
        curt = {"seq": int(m.group(1)), "total": int(m.group(2)),
                "names": int(m.group(3)), "c": collections.Counter()}
        tblocks.append(curt); continue
    m = tc_re.match(ln)
    if m and curt is not None:
        curt["c"][m.group(2)] = int(m.group(1)); continue

print("== Q2 IMPORTS headers ==")
print("total headers: %d" % len(dumps))
print("first total=%d entries=%d | last total=%d entries=%d"
      % (dumps[0]["total"], len(dumps[0]["e"]), dumps[-1]["total"], len(dumps[-1]["e"])))
ent_counts = collections.Counter(len(d["e"]) for d in dumps)
print("ring entry-count histogram: %s" % dict(ent_counts))

deltas = []
for a, b in zip(dumps, dumps[1:]):
    deltas.append((b["idx"], b["total"] - a["total"]))
nz = [d for d in deltas if d[1] != 0]
print("deltas: n=%d  nonzero=%d  zero=%d" % (len(deltas), len(nz), len(deltas) - len(nz)))
print("delta at heartbeat 1 (hb_idx,delta): %r" % ((deltas[0] if deltas else None),))
if nz:
    pk = max(nz, key=lambda x: x[1])
    print("PEAK nonzero delta: hb_idx=%d delta=%d (running total there=%d)"
          % (pk[0], pk[1], next(d["total"] for d in dumps if d["idx"] == pk[0])))
    print("LAST nonzero delta: hb_idx=%d delta=%d" % nz[-1])
print("changed-header indices (delta!=0): %s" % [d[0] for d in nz])
print("delta>1000 count=%d ; delta>=100 count=%d"
      % (sum(1 for d in deltas if d[1] > 1000), sum(1 for d in deltas if d[1] >= 100)))
print("per-heartbeat deltas (idx,delta,total):")
for d in deltas:
    print("   hb%-4d delta=%-8d total=%d" % (d[0], d[1], next(x["total"] for x in dumps if x["idx"] == d[0])))


