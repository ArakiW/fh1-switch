# -*- coding: utf-8 -*-
import os
BASE=r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
out=[]
def dump(fn,a,b,tag):
    lines=open(os.path.join(BASE,fn),encoding="utf-8",errors="replace").readlines()
    out.append("="*100); out.append("### %s  %s lines %d-%d"%(tag,fn,a,b))
    for i in range(a-1,min(len(lines),b)):
        out.append("%6d: %s"%(i+1,lines[i].rstrip("\n")))
dump("pinyon_shift_recomp.196.cpp",19540,19760,"sub_82A746F8 (10 entries) + sub_82A74820 start")
dump("pinyon_shift_recomp.72.cpp",18780,18930,"sub_82A74820 full")
open(r"E:/AI/FH1_SWITCH/eden-test/_scratch/_laneE_job.txt","w",encoding="utf-8").write("\n".join(out))
print("written")
