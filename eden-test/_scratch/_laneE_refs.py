# -*- coding: utf-8 -*-
import os,re,json
BASE=r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
TUS=sorted(f for f in os.listdir(BASE) if f.startswith("pinyon_shift_recomp.") and f.endswith(".cpp"))
# Build a single pass line-index: read every line once, test many patterns
targets=["82A74820","82A748A0","82A748AC","82A748D4","82A748E4","82474F98","82474FA8","82474FBC"]
# name-based (generated C++ calls)
name_rx=re.compile(r"sub_("+"|".join(targets)+r")\b")
# addr-based: any 0x<addr> token in a comment
addr_rx=re.compile(r"0x("+"|".join(targets)+r")\b",re.I)
br_rx=re.compile(r"^\s*(?://\s*)?(bl|b|bla|bctrl|bctr|mtctr)\s+(0x[0-9A-Fa-f]+|sub_[0-9A-Fa-f]+|__imp__\w+)",re.I)
res={t:[] for t in targets}
for t in TUS:
    with open(os.path.join(BASE,t),encoding="utf-8",errors="replace") as f:
        for i,l in enumerate(f,1):
            mname=name_rx.search(l)
            if mname: res[mname.group(1)].append((t,i,l.rstrip(),"name"))
            for m in addr_rx.finditer(l):
                res[m.group(1).upper()].append((t,i,l.rstrip(),"addr"))
            mb=br_rx.match(l)
            if mb:
                tgt=mb.group(2)
                if tgt.lower().startswith("0x"):
                    k=tgt[2:].upper()
                    if k in res: res[k].append((t,i,"BRANCH "+l.rstrip(),"branch"))
                else:
                    nm=tgt[4:].upper() if tgt.lower().startswith("sub_") else None
                    if nm in res: res[nm].append((t,i,"BRANCH "+l.rstrip(),"branch"))
for t in targets:
    seen=set(); uniq=[]
    for e in res[t]:
        key=(e[0],e[1],e[3])
        if key in seen: continue
        seen.add(key); uniq.append(e)
    print("\n##### target 0x%s : %d raw hits"%(t,len(res[t])))
    for e in uniq[:40]:
        print("   [%s] %s:%d: %s"%(e[3],e[0],e[1],e[2].strip()[:130]))
    if len(uniq)>40: print("   ... %d more"%(len(uniq)-40))
