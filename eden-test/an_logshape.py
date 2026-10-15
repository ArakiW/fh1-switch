import re, collections
LOG = r"E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\log\eden_log.txt"
rx = re.compile(r"^\[\s*([0-9.]+)\] ([A-Za-z0-9_.]+) <(\w+)> ([^:]+):(\d+):(.*)$")
cat = collections.Counter(); samples = {}
n=0
with open(LOG,encoding="utf-8",errors="replace") as f:
    for line in f:
        n+=1
        line=line.rstrip("\n")
        if "Unmapped" in line: continue
        m=rx.match(line)
        if m:
            key=(m.group(2), m.group(3), m.group(4))
        else:
            key=("??","??","??")
        cat[key]+=1
        if key not in samples: samples[key]=line
print("total lines", n, " non-unmapped", sum(cat.values()))
for k,c in cat.most_common(40):
    print("%7d  %-14s %-8s %s" % (c, k[0], k[1], k[2]))
    print("          e.g. " + samples[k][:190])