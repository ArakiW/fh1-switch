import os,re
ROOT=r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/rexglue"
pats={"SetAffinity callers":re.compile(r"SetAffinity"),
      "SystemHeapAlloc impl":re.compile(r"uint32_t Memory::SystemHeapAlloc|SystemHeapAlloc\(uint32_t size")}
files=[]
for dp,dn,fn in os.walk(ROOT):
    dn[:]=[d for d in dn if d not in {"thirdparty",".git","__pycache__"}]
    for f in fn:
        if f.endswith((".h",".cpp",".c",".hpp")): files.append(os.path.join(dp,f))
for k,p in pats.items():
    print("\n===== %s ====="%k)
    n=0
    for f in files:
        try: lines=open(f,encoding="utf-8",errors="replace").read().splitlines()
        except Exception: continue
        for ln,line in enumerate(lines,1):
            if p.search(line):
                n+=1; print("  %s:%d: %s"%(os.path.relpath(f,ROOT),ln,line.strip()[:150]))
    print("  TOTAL=%d"%n)