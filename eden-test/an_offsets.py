import re, collections, os
rx = re.compile(r"^\[\s*([0-9.]+)\] HW\.Memory <Error> core/memory\.cpp:(\d+):operator\(\): Unmapped (Read|Write)(8|16|32|64) @ 0x([0-9A-Fa-f]+)(?: = 0x([0-9A-Fa-f]+))?\s*$")
P = r"E:\AI\FH1_SWITCH\eden-test\runs\\"
runs=[("THIS  0x21E9337FE0", os.path.join(P,"imptotals-20261003-163226","eden_log.RUN.txt"), 0x21E9337FE0),
      ("BASE  0x21D91BBFE0", os.path.join(P,"hoststash-20261003-151310","eden_log.PRIOR.txt"), 0x21D91BBFE0),
      ("OLD   0x21F72F9FE0", os.path.join(P,"printfprobe-20261003-055953","eden_log.RUN.txt"), 0x21F72F9FE0)]
for label,path,base in runs:
    prof=collections.defaultdict(collections.Counter)
    for line in open(path,encoding="utf-8",errors="replace"):
        m=rx.match(line.rstrip("\n"))
        if m:
            a=int(m.group(5),16)
            if base<=a<base+0x40: prof[a-base][m.group(3)+m.group(4)]+=1
    print("### %s   (base 0x%012X, decimal %d)"%(label,base,base))
    print("   off  addr          R/W breakdown")
    for off in sorted(prof):
        d=prof[off]
        print("   +0x%02X 0x%012X  %s"%(off,base+off, dict(d)))
    print()
print("=== congruence check: normalized offset->op sets must be identical ===")
sigs=[]
for label,path,base in runs:
    prof=collections.defaultdict(collections.Counter)
    for line in open(path,encoding="utf-8",errors="replace"):
        m=rx.match(line.rstrip("\n"))
        if m:
            a=int(m.group(5),16)
            if base<=a<base+0x40: prof[a-base][m.group(3)+m.group(4)]+=1
    sigs.append((label,base,tuple(sorted((off,tuple(sorted(v))) for off,v in prof.items()))))
s0=sigs[0][2]
for label,base,s in sigs:
    print("  %s : signature %s" % (label, "IDENTICAL to THIS RUN" if s==s0 else "DIFFERENT"))