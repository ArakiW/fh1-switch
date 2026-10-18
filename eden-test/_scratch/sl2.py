import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from blk2 import read_full
import json
from blk2 import IDX

name = sys.argv[1]
idx = json.load(open(IDX, "r", encoding="utf-8"))
mod, fn, start, body = read_full(name, idx)
d = dict(body)
lo = int(sys.argv[2]); hi = int(sys.argv[3])
print("### %s (%s/%s) lines %d..%d   [body L%d..L%d]" % (name, mod, fn, lo, hi, body[0][0], body[-1][0]))
for ln in range(lo, min(hi, max(d)) + 1):
    if ln in d:
        print("%6d| %s" % (ln, d[ln].rstrip()[:150]))
