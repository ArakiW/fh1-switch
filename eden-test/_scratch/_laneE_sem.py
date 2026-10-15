import os,re
BASE=r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
tus=sorted(f for f in os.listdir(BASE) if f.startswith("pinyon_shift_recomp.") and f.endswith(".cpp"))
print("### the single 'NtReleaseSemaphore' loose hit (exact regex missed it):")
for t in tus:
    with open(os.path.join(BASE,t),'r',encoding='utf-8',errors='replace') as f:
        for i,l in enumerate(f,1):
            if "ReleaseSemaphore" in l:
                print("   %s:%d: %r"%(t,i,l.rstrip()))
print()
# strict census: how is a semaphore EVER released? any spelling
pat=re.compile(r"(Semaphore|SEMAPHORE|semaphore)",)
from collections import Counter
c=Counter(); sites=[]
for t in tus:
    with open(os.path.join(BASE,t),'r',encoding='utf-8',errors='replace') as f:
        for i,l in enumerate(f,1):
            for m in pat.finditer(l):
                c[m.group(1)]+=1
            if pat.search(l): sites.append((t,i,l.rstrip()))
print("### loose 'semaphore' token counts:",dict(c))
print("### lines containing 'semaphore' (ci):",len(sites))
for t,i,l in sites: print("   %s:%d: %s"%(t,i,l.strip()[:150]))
