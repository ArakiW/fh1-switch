import os,re
ROOT=r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/rexglue"
pats={
 "current_cpu USES":        re.compile(r"current_cpu"),
 "pcr_address_ uses":       re.compile(r"pcr_address_"),
 "SystemHeapAlloc def":     re.compile(r"SystemHeapAlloc"),
 "Fill(pcr / zero pcr":     re.compile(r"Fill\(\s*pcr|pcr.*Fill\("),
 "GetFakeCpuNumber":        re.compile(r"GetFakeCpuNumber"),
}
files=[]
for dp,dn,fn in os.walk(ROOT):
    dn[:]=[d for d in dn if d not in {"thirdparty",".git","__pycache__"}]
    for f in fn:
        if f.endswith((".h",".cpp",".c",".hpp")): files.append(os.path.join(dp,f))
counts={k:0 for k in pats}; hits={k:[] for k in pats}
for f in files:
    try: lines=open(f,encoding="utf-8",errors="replace").read().splitlines()
    except Exception: continue
    for ln,line in enumerate(lines,1):
        for k,p in pats.items():
            if p.search(line):
                counts[k]+=1
                if len(hits[k])<22: hits[k].append("%s:%d: %s"%(os.path.relpath(f,ROOT),ln,line.strip()[:150]))
for k in pats:
    print("\n===== %s TOTAL=%d ====="%(k,counts[k]))
    for h in hits[k]: print("  "+h)