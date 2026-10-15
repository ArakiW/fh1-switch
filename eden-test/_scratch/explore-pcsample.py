import re
from collections import Counter
from pathlib import Path
F = Path(r"E:\AI\FH1_SWITCH\eden-test\runs\gfx-20261005-225442\fh1_call_census.log")
txt = F.read_text(errors="replace")
# last PC-SAMPLE block only
blocks = txt.split("PC-SAMPLE entries=")
last = blocks[-1]
print("last PC-SAMPLE block chars:", len(last))
fns = re.findall(r"i=\d+\s+fn=(\S+)", last)
print("samples in last block:", len(fns))
c = Counter(fns)
print("distinct fns:", len(c))
for n, k in c.most_common(12):
    print("   %-16s %d" % (n, k))
print()
# how many PC-SAMPLE blocks / entries over time
hdr = re.findall(r"PC-SAMPLE entries=(\d+) samples=(\d+)", txt)
print("PC-SAMPLE headers:", len(hdr), "first:", hdr[0] if hdr else None, "last:", hdr[-1] if hdr else None)
print()
# CALL-CENSUS all_indirect over time
ai = re.findall(r"CALL-CENSUS all_indirect=(\d+)", txt)
print("all_indirect samples:", len(ai), "distinct:", sorted(set(ai), key=int))
print()
wt = re.findall(r"watched_total=(\d+)", txt)
print("watched_total distinct:", sorted(set(wt), key=int))
