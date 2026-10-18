import re, os

RUNS = r"E:/AI/FH1_SWITCH/eden-test/runs"
TAGS = ["fnw55-20261017-170547", "fnw56-20261017-174604"]

alive = re.compile(r'alive\s+(\d+)\s*s')
mark  = re.compile(r'MARK\s+(.*)')
stamp = re.compile(r'^\[\s*([0-9.]+)\s*s\]')

for tag in TAGS:
    d = os.path.join(RUNS, tag)
    print("=" * 88)
    print(tag)
    for fn in ("fh1_trace.log", "fh1_crash.log"):
        p = os.path.join(d, fn)
        if not os.path.exists(p):
            print("  %s : MISSING" % fn); continue
        lines = open(p, "r", encoding="latin-1", errors="replace").read().split("\n")
        al = [int(m.group(1)) for L in lines if (m := alive.search(L))]
        st = [float(m.group(1)) for L in lines if (m := stamp.match(L))]
        mk = [m.group(1).strip() for L in lines if (m := mark.search(L))]
        print("  %-16s lines=%-7d alive_marks=%-5d max_alive=%-6s stamps=%-5d max_stamp=%-8s size=%d"
              % (fn, len(lines), len(al), max(al) if al else "-",
                 len(st), max(st) if st else "-", os.path.getsize(p)))
        if fn == "fh1_trace.log" and mk:
            print("     MARK order: %s" % " -> ".join(mk))
        if fn == "fh1_trace.log" and al:
            print("     alive seq head: %s ... tail: %s" % (al[:6], al[-6:]))
    # census block count + size
    p = os.path.join(d, "fh1_call_census.log")
    if os.path.exists(p):
        txt = open(p, "r", encoding="latin-1", errors="replace").read()
        nb = txt.count("FN-WATCH cumulative")
        print("  census: %d B, %d FN-WATCH blocks" % (len(txt), nb))
    print()
