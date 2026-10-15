import os,re
ROOT=r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/rexglue"
pats={
 "ctx.r1 = / r1 init (thread entry ctor)": re.compile(r"(\.r1\s*=|\br1\s*=\s*0x|context\(\)->r1|ctx\.r1)"),
 "r13 mentions only (exact list)":          re.compile(r"\br13\b"),
 "pcr-> / kpcr":                            re.compile(r"\bpcr\b|GetCurrentPrc|KPCR|kpcr"),
}
files=[]
for dp,dn,fn in os.walk(ROOT):
    dn[:]=[d for d in dn if d not in {"thirdparty",".git","__pycache__","graphics"}]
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
                if len(hits[k])<40: hits[k].append("%s:%d: %s"%(os.path.relpath(f,ROOT),ln,line.strip()[:140]))
for k in pats:
    print("\n===== %s TOTAL=%d ====="%(k,counts[k]))
    for h in hits[k]: print("  "+h)