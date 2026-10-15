# -*- coding: utf-8 -*-
import os,re
BASE=r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
TUS=sorted(f for f in os.listdir(BASE) if f.startswith("pinyon_shift_recomp.") and f.endswith(".cpp"))
# Which functions does sub_82AED388 (166:22415) and sub_82A65D38 (163,182) live in / call
for p,ln in [("pinyon_shift_recomp.166.cpp",22415),("pinyon_shift_recomp.163.cpp",19931),
             ("pinyon_shift_recomp.182.cpp",20223)]:
    lines=open(os.path.join(BASE,p),encoding="utf-8",errors="replace").readlines()
    fn=None
    for i in range(ln-1,max(0,ln-800),-1):
        m=re.match(r"DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]+)\)",lines[i])
        if m: fn=m.group(1); break
    print("\n### caller of wait: %s:%d  inside %s"%(p,ln,fn))
    for i in range(max(0,ln-40),ln+6):
        print("%6d: %s"%(i+1,lines[i].rstrip("\n")))
