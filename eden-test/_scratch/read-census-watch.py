import os, re

RUN = r"E:/AI/FH1_SWITCH/eden-test/runs/spin47-20261007-201948"
fp = os.path.join(RUN, "fh1_call_census.log")

with open(fp, "r", encoding="utf-8", errors="replace") as fh:
    lines = fh.read().split("\n")
print("census lines:", len(lines))

idxs = [i for i, L in enumerate(lines) if "FN-WATCH" in L]
print("FN-WATCH marker lines:", idxs[:10])

if idxs:
    start = idxs[0]
    # print until we hit another all-caps section header or 200 lines
    out = []
    for i in range(start, min(len(lines), start + 200)):
        L = lines[i]
        out.append(L)
        if i > start and re.match(r"^[A-Z][A-Z0-9 _-]{6,}", L) and "entries=" not in L and "fn_watch_total" not in L:
            out.append("---- (next section: %s)" % L[:80])
            break
    for L in out:
        print(L[:190])
else:
    print("--- no FN-WATCH; showing all-caps section headers found ---")
    seen = set()
    for i, L in enumerate(lines):
        s = L.strip()
        if re.match(r"^[A-Z][A-Z0-9 _()\[\].-]{5,}$", s) and s not in seen:
            seen.add(s)
            print("%6d| %s" % (i + 1, s[:120]))
    print("total distinct headers:", len(seen))