# -*- coding: utf-8 -*-
import os,re
BASE=r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
# 1) what is sub_82A7E6B0 / sub_82A7E374 etc (common C++ runtime thunks)
def find_def(name):
    rx=re.compile(r"DEFINE_REX_FUNC\("+name+r"\)")
    for t in sorted(os.listdir(BASE)):
        if not t.startswith("pinyon_shift_recomp."): continue
        p=os.path.join(BASE,t)
        lines=open(p,encoding="utf-8",errors="replace").readlines()
        for i,l in enumerate(lines):
            if rx.search(l):
                out=["### %s in %s:%d"%(name,t,i+1)]
                for j in range(i,min(len(lines),i+30)):
                    out.append("%6d: %s"%(j+1,lines[j].rstrip("\n")))
                return "\n".join(out)
    return "%s NOT FOUND"%name
res=[find_def(n) for n in ["sub_82A7E6B0","sub_82A7E374","sub_82A7DE50","sub_82A72E80","sub_82A6D958","sub_82A72E08","sub_82A72FFC"]]
open(r"E:/AI/FH1_SWITCH/eden-test/_scratch/_laneE_thunks.txt","w",encoding="utf-8").write("\n\n".join(res))
print("ok")
