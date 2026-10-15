import re, collections, sys, glob, os
rx_line = re.compile(r"^\[\s*([0-9.]+)\] HW\.Memory <Error> core/memory\.cpp:(\d+):operator\(\): Unmapped (Read|Write)(8|16|32|64) @ 0x([0-9A-Fa-f]+)(?: = 0x([0-9A-Fa-f]+))?\s*$")
PREFIX = "E:\\AI\\FH1_SWITCH\\eden-test\\runs\\"

def analyze(path, label):
    ev=[]
    with open(path,"r",encoding="utf-8",errors="replace") as f:
        for line in f:
            m=rx_line.match(line.rstrip("\n"))
            if m: ev.append((float(m.group(1)), m.group(3), int(m.group(5),16)))
    addr=collections.Counter(e[2] for e in ev)
    uniq=sorted(addr)
    cl=[]
    if uniq:
        s=e=uniq[0]
        for a in uniq[1:]:
            if a-e<=0x1000: e=a
            else: cl.append((s,e)); s=e=a
        cl.append((s,e))
    t1=max((e[0] for e in ev), default=0)
    print("### %s  file=%s" % (label, os.path.basename(path)))
    print("  unmapped_total=%d  distinct_addrs=%d  clusters=%d  log_end_ts=%.3f" % (len(ev), len(addr), len(cl), t1))
    for (lo,hi) in cl:
        sel=[x for x in ev if lo<=x[2]<=hi]
        vals=sorted(set(x[2] for x in sel))
        st=sorted(set(vals[i+1]-vals[i] for i in range(len(vals)-1)))
        print("   0x%016X-0x%016X span=%d n=%d R=%d W=%d nd=%d t=[%.3f,%.3f] strides=%s" % (
            lo,hi,hi-lo+1,len(sel),sum(1 for x in sel if x[1]=="Read"),sum(1 for x in sel if x[1]=="Write"),
            len(vals), min(x[0] for x in sel), max(x[0] for x in sel), [hex(s) for s in st][:6]))

analyze(os.path.join(PREFIX,"imptotals-20261003-163226","eden_log.PRIOR.txt"),"IMPTOTALS PRIOR (hoststash run)")

print()
print("=== scanning all runs/*.txt for unmapped totals ===")
rows=[]
for f in glob.glob(os.path.join(PREFIX,"**","*.txt"), recursive=True):
    try:
        if os.path.getsize(f) < 50000: continue
        n=0; last=0.0
        with open(f,"r",encoding="utf-8",errors="replace") as fh:
            for line in fh:
                if "Unmapped" in line:
                    n+=1
                    m=rx_line.match(line.rstrip("\n"))
                    if m: last=max(last,float(m.group(1)))
        rows.append((n,last,f))
    except Exception:
        pass
rows.sort(reverse=True)
for n,last,f in rows:
    print("%9d  end=%.1fs  %s" % (n,last,f.replace(PREFIX,"")))