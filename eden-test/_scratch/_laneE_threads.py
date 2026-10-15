# -*- coding: utf-8 -*-
import os
BASE=r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
out=[]
def dump(fn,ln,tag,pre,post):
    lines=open(os.path.join(BASE,fn),encoding="utf-8",errors="replace").readlines()
    out.append("="*100); out.append("### %s   %s:%d"%(tag,fn,ln))
    for i in range(max(0,ln-pre),min(len(lines),ln+post)):
        out.append("%6d: %s"%(i+1,lines[i].rstrip("\n")))
dump("pinyon_shift_recomp.155.cpp",21106,"ExCreateThread #1 (no enclosing func)",45,30)
dump("pinyon_shift_recomp.41.cpp",19660,"ExCreateThread #2 in sub_82A7CEF0",45,35)
dump("pinyon_shift_recomp.84.cpp",19182,"ExCreateThread #3 in sub_82A74900",55,45)
open(r"E:/AI/FH1_SWITCH/eden-test/_scratch/_laneE_threads.txt","w",encoding="utf-8").write("\n".join(out))
print("ok")
