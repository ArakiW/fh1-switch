import re, collections, os
rx = re.compile(r"^\[\s*([0-9.]+)\] HW\.Memory <Error> core/memory\.cpp:(\d+):operator\(\): Unmapped (Read|Write)(8|16|32|64) @ 0x([0-9A-Fa-f]+)(?: = 0x([0-9A-Fa-f]+))?\s*$")
P = r"E:\AI\FH1_SWITCH\eden-test\runs\\"
def an(path,label):
    ev=[]
    for line in open(path,encoding="utf-8",errors="replace"):
        m=rx.match(line.rstrip("\n"))
        if m: ev.append((float(m.group(1)),m.group(3),int(m.group(5),16),int(m.group(6),16) if m.group(6) else None))
    if not ev: print(label,"-> no unmapped"); return
    t1=max(e[0] for e in ev)
    host=[e for e in ev if 0x2100000000<=e[2]<0x2200000000]
    hh=collections.Counter(e[2] for e in host)
    print("### %s"%label)
    print("   total=%d  duration=%.1fs  rate=%.1f/s"%(len(ev),t1,len(ev)/t1))
    print("   host(0x21..) accesses=%d  rate=%.2f/s  distinct_addrs=%d"%(len(host),len(host)/t1,len(hh)))
    # cluster host addrs at 4K gap
    u=sorted(hh); cl=[]
    if u:
        s=e=u[0]
        for a in u[1:]:
            if a-e<=0x1000: e=a
            else: cl.append((s,e)); s=e=a
        cl.append((s,e))
    for lo,hi in cl:
        sel=[e for e in host if lo<=e[2]<=hi]
        vals=sorted(set(e[2] for e in sel))
        st=sorted(set(vals[i+1]-vals[i] for i in range(len(vals)-1)))
        print("     HOSTCLUSTER 0x%012X-0x%012X span=%dB n=%d distinct=%d strides=%s"%(lo,hi,hi-lo+1,len(sel),len(vals),[hex(s) for s in st][:6]))
    print()
an(os.path.join(P,"imptotals-20261003-163226","eden_log.RUN.txt"),  "THIS RUN (imptotals 16:32:26, 420.4s)")
an(os.path.join(P,"imptotals-20261003-163226","eden_log.PRIOR.txt"), "PRIOR / hoststash RUN (1,184, 37.9s)")
an(os.path.join(P,"hoststash-20261003-151310","eden_log.PRIOR.txt"),"143,832 BASELINE (prio3b, 600.9s)")
an(os.path.join(P,"printfprobe-20261003-055953","eden_log.RUN.txt"),"183,840 run (printfprobe, 600.3s)")