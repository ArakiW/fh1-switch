import re, collections
T = r"E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\sdmc\fh1_trace.log"
lines = open(T, encoding="utf-8", errors="replace").read().split("\n")
print("lines", len(lines))
tags = collections.Counter()
for l in lines:
    s = l.strip()
    if not s: continue
    m = re.match(r"^([A-Z][A-Za-z0-9_.]{0,14})\b", s)
    tags[m.group(1) if m else "(other)"] += 1
for t, c in tags.most_common(45):
    print("%7d  %s" % (c, t))