# -*- coding: utf-8 -*-
import os,re
BASE=r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
TUS=sorted(f for f in os.listdir(BASE) if f.startswith("pinyon_shift_recomp.") and f.endswith(".cpp"))
def alladdrs(name):
    r=re.compile(r"^\s*registrar->SetFunction\((0x[0-9A-Fa-f]+),\s*"+name+r"\)")
    out=[]
    for line in open(os.path.join(BASE,"pinyon_shift_register.cpp"),encoding="utf-8",errors="replace"):
        m=r.match(line)
        if m: out.append(int(m.group(1),16))
    return out
targets=["sub_82A6C940","sub_82AED388","sub_82C204B8","sub_82A65D38","sub_82CC6478","sub_82A74820","sub_82A74900"]
def refs(tgt):
    addrs=alladdrs(tgt)
    aset=set("%08X"%a for a in addrs)
    rx_name=re.compile(r"\b"+tgt+r"\b")
    rx_addr=re.compile(r"0x("+"|".join(sorted(aset))+r")\b",re.I)
    hits=[]
    for t in TUS:
        with open(os.path.join(BASE,t),encoding="utf-8",errors="replace") as f:
            for i,l in enumerate(f,1):
                isdef = ("DEFINE_REX_FUNC(%s)"%tgt) in l
                if isdef: continue
                if rx_name.search(l): hits.append((t,i,l.strip(),"name"))
                for m in rx_addr.finditer(l):
                    hits.append((t,i,l.strip(),"addr:"+m.group(1).upper()))
    return addrs,hits
for t in targets:
    a,h=refs(t)
    print("\n##### %s  entries=%s  refs(excl. own DEFINE)=%d"%(t,[hex(x) for x in a],len(h)))
    seen=set()
    for e in h:
        k=(e[0],e[1],e[3][:12])
        if k in seen: continue
        seen.add(k)
        print("   [%s] %s:%d: %s"%(e[3],e[0],e[1],e[2][:120]))
