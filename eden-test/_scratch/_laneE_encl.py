# -*- coding: utf-8 -*-
import os,re
BASE=r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
def enclosing(p,ln):
    lines=open(os.path.join(BASE,p),encoding="utf-8",errors="replace").readlines()
    for i in range(ln-1,max(0,ln-600),-1):
        m=re.match(r"DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]+)\)",lines[i])
        if m: return m.group(1),i+1
    return None,None
for p,ln in [("pinyon_shift_recomp.155.cpp",21106),("pinyon_shift_recomp.41.cpp",19660),
             ("pinyon_shift_recomp.84.cpp",19182),("pinyon_shift_recomp.174.cpp",19928),
             ("pinyon_shift_recomp.144.cpp",20818),("pinyon_shift_recomp.155.cpp",21005),
             ("pinyon_shift_recomp.212.cpp",39703),("pinyon_shift_recomp.26.cpp",20146),
             ("pinyon_shift_recomp.62.cpp",19668),("pinyon_shift_recomp.67.cpp",18964),
             ("pinyon_shift_recomp.72.cpp",18786)]:
    fn,dl=enclosing(p,ln)
    print("%s:%d  inside %s (defined line %s)"%(p,ln,fn,dl))
