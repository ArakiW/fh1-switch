import os, sys, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from calls import load_index, read_body, GEN

name = sys.argv[1]
idx = load_index()
mod, fn, start, body = read_body(name, idx)
d = {}
for ln, L in body:
    d[ln] = L
lo = int(sys.argv[2]); hi = int(sys.argv[3])
print("### %s (%s/%s) lines %d..%d" % (name, mod, fn, lo, hi))
for ln in range(lo, min(hi, max(d)) + 1):
    if ln in d:
        print("%6d| %s" % (ln, d[ln].rstrip()[:150]))
