import re, os, collections
B = r"E:\AI\FH1_SWITCH\eden-test\runs\hostptr-20261003-174548"
def rd(p):
    with open(p, "r", encoding="utf-8", errors="replace") as f:
        return f.read().splitlines()
L = rd(os.path.join(B, "fh1_imports.log"))
hdr_re = re.compile(r"^IMPORTS total=(\d+) tail \(([^)]*)\):")
imp_re = re.compile(r"^\s*IMP\s+(\S+)\s*$")
tot_re = re.compile(r"^IMPORT-TOTALS seq=(\d+) total=(\d+) names=(\d+)")
tc_re  = re.compile(r"^\s*TOTAL\s+(\d+)\s+(\S+)\s*$")
dumps=[]; tblocks=[]; cur=None; curt=None
for ln in L:
    m=hdr_re.match(ln)
    if m: cur={"idx":len(dumps)+1,"total":int(m.group(1)),"label":m.group(2),"e":[]}; dumps.append(cur); continue
    m=imp_re.match(ln)
    if m and cur is not None: cur["e"].append(m.group(1)); continue
    m=tot_re.match(ln)
    if m: curt={"seq":int(m.group(1)),"total":int(m.group(2)),"names":int(m.group(3)),"c":collections.Counter()}; tblocks.append(curt); continue
    m=tc_re.match(ln)
    if m and curt is not None: curt["c"][m.group(2)]=int(m.group(1)); continue

def comp(d,label):
    c=collections.Counter(d["e"]); print("-- %s: hb_idx=%d label=%s total=%d ring=%d distinct=%d"%(label,d["idx"],d["label"],d["total"],len(d["e"]),len(c)))
    for n,k in c.most_common(): print("     %4d  %s"%(k,n))
print("== Q1 ring composition (RUN B) ==")
comp(dumps[0],"FIRST dump"); comp(dumps[-1],"LAST dump"); comp(dumps[-2],"2nd-to-last dump")
print("last two ring dumps byte-identical: %s"%(dumps[-1]["e"]==dumps[-2]["e"]))
same=[i for i in range(1,len(dumps)) if dumps[i]["e"]==dumps[i-1]["e"]]
print("count of consecutive-identical ring pairs: %d ; first identical pair at hb_idx=%s"%(len(same), same[0]+1 if same else None))
# first hb index where ring stops changing
for i in range(1,len(dumps)):
    if dumps[i]["e"]!=dumps[i-1]["e"]: last_change=i+1
print("LAST hb_idx where the ring CONTENT changed: %d"%last_change)
print("distinct ring contents over whole run: %d"%len({tuple(d["e"]) for d in dumps}))

print()
print("== Q6 IMPORT-TOTALS ==")
print("blocks: %d ; seq range %d..%d"%(len(tblocks),tblocks[0]["seq"],tblocks[-1]["seq"]))
print("first block: seq=%d total=%d names=%d ; last block: seq=%d total=%d names=%d"%(tblocks[0]["seq"],tblocks[0]["total"],tblocks[0]["names"],tblocks[-1]["seq"],tblocks[-1]["total"],tblocks[-1]["names"]))
tot_seq={b["seq"]:b["total"] for b in tblocks}
print("IMPORT-TOTALS total changes: %s"%[b["seq"] for a,b in zip(tblocks,tblocks[1:]) if b["total"]!=a["total"]])
# align seq with IMPORTS dump index
al=[(b["seq"],b["total"],dumps[b["seq"]]["total"]) for b in tblocks[:15]]
print("seq vs IMPORTS-idx total alignment (first 15): %s"%al)
last=tblocks[-1]; hb12=[b for b in tblocks if b["seq"]==12][0]
print("-- LAST block seq=%d total=%d names=%d  (census sum=%d)"%(last["seq"],last["total"],last["names"],sum(last["c"].values())))
for n,k in last["c"].most_common(): print("   TOTAL %6d  %s"%(k,n))
print("-- seq=12 block total=%d names=%d (census sum=%d)"%(hb12["total"],hb12["names"],sum(hb12["c"].values())))
a=hb12["c"]; b=last["c"]
grew=[(n,a.get(n,0),b[n]) for n in b if b[n]>a.get(n,0)]
new=[(n,b[n]) for n in b if n not in a]
print("NAMES NEW after seq 12: %d -> %s"%(len(new),new))
print("NAMES GREW after seq 12 (name, at12, atEnd): %s"%sorted(grew))
print("seq12 names absent at end: %s"%[n for n in a if n not in b])
print("seq12 census top10: %s"%a.most_common(10))
