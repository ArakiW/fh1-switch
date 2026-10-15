import os,re,sys
BASE=r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
tus=sorted(f for f in os.listdir(BASE) if f.startswith("pinyon_shift_recomp.") and f.endswith(".cpp"))
print("TUs:",len(tus))
# positive control: does sub_82465EC0 appear?
pat=re.compile(r"sub_82465EC0")
hits=0; files=set()
for t in tus:
    p=os.path.join(BASE,t)
    with open(p,'r',encoding='utf-8',errors='replace') as f:
        for i,l in enumerate(f,1):
            if "sub_82465EC0" in l:
                hits+=1; files.add((t,i))
print("POSITIVE CONTROL sub_82465EC0 occurrences:",hits)
for x in sorted(files): print("  ",x)
