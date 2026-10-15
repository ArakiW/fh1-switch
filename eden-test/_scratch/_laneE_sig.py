import os,re
BASE=r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
tus=sorted(f for f in os.listdir(BASE) if f.startswith("pinyon_shift_recomp.") and f.endswith(".cpp"))
# LOOSE census of every signalling primitive spelling
loose=re.compile(r"(SetEvent|ReleaseSemaphore|SetSemaphoreCount|PulseEvent|KeSetEvent|NtSetEvent|KeReleaseSemaphore|NtReleaseSemaphore|KePulseEvent|NtPulseEvent|SignalSynchronization)",re.I)
from collections import Counter
c=Counter()
sites=[]
for t in tus:
    p=os.path.join(BASE,t)
    with open(p,'r',encoding='utf-8',errors='replace') as f:
        for i,l in enumerate(f,1):
            if loose.search(l):
                for m in loose.finditer(l):
                    c[m.group(1)]+=1
                sites.append((t,i,l.rstrip()))
print("=== LOOSE token counts across %d TUs ==="%len(tus))
for k,v in sorted(c.items()): print("  %-28s %d"%(k,v))
print("=== total matching LINES:",len(sites))
open(r"E:/AI/FH1_SWITCH/eden-test/_scratch/_laneE_signal_sites.txt","w",encoding="utf-8").write(
  "\n".join("%s:%d: %s"%(t,i,l) for t,i,l in sites))
# positive control
ctl=0
for t in tus:
    with open(os.path.join(BASE,t),'r',encoding='utf-8',errors='replace') as f:
        for l in f:
            if "NtWaitForSingleObjectEx" in l: ctl+=1
print("POSITIVE CONTROL NtWaitForSingleObjectEx lines:",ctl)
