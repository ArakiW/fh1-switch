import os
BASE=r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
out=[]
def dump(fn,ln,tag,pre,post):
    p=os.path.join(BASE,fn)
    lines=open(p,'r',encoding='utf-8',errors='replace').readlines()
    out.append("="*100); out.append("### %s  %s:%d"%(tag,fn,ln))
    for i in range(max(0,ln-pre),min(len(lines),ln+post)):
        out.append("%6d: %s"%(i+1,lines[i].rstrip("\n")))
dump("pinyon_shift_recomp.6.cpp",1018,"THE ONLY NtReleaseSemaphore",70,25)
dump("pinyon_shift_recomp.174.cpp",19928,"NtCreateSemaphore",55,40)
open(r"E:/AI/FH1_SWITCH/eden-test/_scratch/_laneE_sem2.txt","w",encoding="utf-8").write("\n".join(out))
print("ok")
