import re, collections

f = r"E:/AI/FH1_SWITCH/eden-test/runs/fnwatch-20261007-150118/eden_log.RUN.txt"
lines = open(f, "r", errors="replace").read().splitlines()
pat = re.compile(r"\[ *([0-9.]+)\] HW\.Memory <Error> core/memory\.cpp:(\d+):operator\(\): Unmapped (\w+?)(\d+) @ 0x([0-9A-Fa-f]+)(?: = 0x([0-9A-Fa-f]+))?")
ev = []
for i, ln in enumerate(lines):
    m = pat.search(ln)
    if m:
        ev.append((float(m.group(1)), m.group(3)+m.group(4), int(m.group(5),16),
                   int(m.group(6),16) if m.group(6) else None, i))

# group boundaries = the BFF0 "=1" writes
bounds = [k for k,e in enumerate(ev) if e[1]=="Write64" and e[2]==0x21E0B3BFF0]
print("groups:", len(bounds))

# print 3 full groups verbatim
for gi in (1, 2, 40):
    a = bounds[gi]; b = bounds[gi+1]
    print("\n===== group %d  (%d events, t=%.3f..%.3f) =====" % (gi, b-a, ev[a][0], ev[b][0]))
    for e in ev[a:b]:
        v = (" = 0x%016X" % e[3]) if e[3] is not None else ""
        print("   %8.3f  %-8s @ 0x%016X%s" % (e[0], e[1], e[2], v))

# histogram of group sizes
sizes = collections.Counter(bounds[i+1]-bounds[i] for i in range(len(bounds)-1))
print("\ngroup size histogram:", sorted(sizes.items())[:20])
# per-group distinct offsets
offc = collections.Counter()
for i in range(len(bounds)-1):
    a,b = bounds[i], bounds[i+1]
    offs = tuple(sorted(set(e[2]-0x21E0B3BFE0 for e in ev[a:b] if e[2]>=0x21E0B3B000)))
    offc[offs]+=1
for k,v in offc.most_common(8):
    print("  offsets", [hex(o) for o in k], "x", v)