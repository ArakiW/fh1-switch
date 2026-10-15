import os
BASE=r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
out=[]
def dump(fn,ln,tag,pre,post):
    p=os.path.join(BASE,fn)
    with open(p,'r',encoding='utf-8',errors='replace') as f:
        lines=f.readlines()
    out.append("="*100)
    out.append("### %s  %s  call-site line %d" % (tag,fn,ln))
    for i in range(max(0,ln-pre),min(len(lines),ln+post)):
        mark=" >>>" if i+1==ln else "    "
        out.append("%s%6d: %s"%(mark,i+1,lines[i].rstrip("\n")))
dump("pinyon_shift_recomp.84.cpp",23970,"sub_82C204B8",60,60)
dump("pinyon_shift_recomp.2.cpp",19809,"sub_82A65D38",70,60)
dump("pinyon_shift_recomp.43.cpp",619,"extra-ref-43",25,25)
open(r"E:/AI/FH1_SWITCH/eden-test/_scratch/_laneE_b2.txt","w",encoding="utf-8").write("\n".join(out))
print("lines written",len(out))
