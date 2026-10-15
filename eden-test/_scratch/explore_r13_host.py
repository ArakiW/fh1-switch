import os, re, sys

ROOT = r"E:/AI/FH1_SWITCH/.local/pinyon-shift"
EXTS = (".h",".hpp",".cpp",".c",".cc",".cxx",".s",".S",".asm",".ld",".sh",".mk",".txt",".json",".cmake")
SKIP = {".git","out","cache","logs","crashes","__pycache__"}

files=[]
for dp,dn,fn in os.walk(ROOT):
    dn[:] = [d for d in dn if d not in SKIP]
    for f in fn:
        if f.endswith(EXTS):
            files.append(os.path.join(dp,f))
print("scanned candidate files:", len(files))

pats = {
 "ctx.r13 ASSIGN"   : re.compile(r"\.r13\b[^;\n]*="),
 "r13 word"         : re.compile(r"\br13\b"),
 "TLS/TPIDR"        : re.compile(r"TPIDR|read_tp|thread.pointer|SetTls|tls_|TLS"),
 "SDA / small data" : re.compile(r"\bSDA2?\b|sdata|sbss|small.data"),
 "tls sections"     : re.compile(r"\.tdata|\.tbss|PT_TLS|init_array_tls"),
}
hits = {k:[] for k in pats}
counts = {k:0 for k in pats}
for f in files:
    try: lines = open(f, encoding="utf-8", errors="replace").read().splitlines()
    except Exception: continue
    for ln,line in enumerate(lines,1):
        for k,p in pats.items():
            if p.search(line):
                counts[k]+=1
                if len(hits[k])<40:
                    hits[k].append("%s:%d: %s"%(os.path.relpath(f,ROOT), ln, line.strip()[:160]))
for k in pats:
    print("\n===== %s  TOTAL=%d =====" % (k, counts[k]))
    for h in hits[k]: print("  "+h)