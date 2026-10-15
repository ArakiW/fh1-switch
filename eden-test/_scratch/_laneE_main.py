# -*- coding: utf-8 -*-
import os
BASE=r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
out=[]
def dump(fn,a,b,tag):
    lines=open(os.path.join(BASE,fn),encoding="utf-8",errors="replace").readlines()
    out.append("="*100); out.append("### %s   %s lines %d-%d"%(tag,fn,a,b))
    for i in range(a-1,min(len(lines),b)):
        out.append("%6d: %s"%(i+1,lines[i].rstrip("\n")))
dump("pinyon_shift_recomp.190.cpp",150,420,"CALLER of sub_82CC6478 (startup path)")
open(r"E:/AI/FH1_SWITCH/eden-test/_scratch/_laneE_main.txt","w",encoding="utf-8").write("\n".join(out))
print("ok")
