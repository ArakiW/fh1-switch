import os
BASE=r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
targets=[("pinyon_shift_recomp.37.cpp",20436,"sub_82A6C940"),
         ("pinyon_shift_recomp.81.cpp",22942,"sub_82AED388"),
         ("pinyon_shift_recomp.84.cpp",23970,"sub_82C204B8"),
         ("pinyon_shift_recomp.2.cpp",19809,"sub_82A65D38"),
         ("pinyon_shift_recomp.43.cpp",619,"extra-ref")]
for fn,ln,tag in targets:
    p=os.path.join(BASE,fn)
    with open(p,'r',encoding='utf-8',errors='replace') as f:
        lines=f.readlines()
    print("="*100)
    print("### %s  %s  call-site line %d" % (tag,fn,ln))
    lo=max(0,ln-70); hi=min(len(lines),ln+45)
    for i in range(lo,hi):
        s=lines[i].rstrip("\n")
        mark=" >>>" if i+1==ln else "    "
        print("%s%6d: %s"%(mark,i+1,s))
