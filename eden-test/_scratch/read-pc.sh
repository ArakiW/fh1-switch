#!/bin/bash
# The PC ring: which guest functions the guest actually entered.
# Addresses are raw on purpose -- eden-test/resolve-fn.py maps them via
# pinyon_shift_init.cpp.  Resolve them here so the answer is readable.
set -u
C=/work/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_call_census.log
echo "=== PC-SAMPLE header (is the hook live?) ==="
grep 'PC-SAMPLE' "$C" | tail -2
echo ""
echo "=== last ring block, with function names resolved ==="
ln=$(grep -n 'PC-SAMPLE' "$C" | tail -1 | cut -d: -f1)
total=$(wc -l < "$C")
sed -n "${ln},${total}p" "$C" | grep -oE 'i=[0-9]+ +fn=[0-9A-Fa-f]+ base=[0-9A-Fa-f]+' \
  | sed -E 's/i=([0-9]+) +fn=([0-9A-Fa-f]+) base=([0-9A-Fa-f]+)/\2 \1 \3/' > /tmp/pc.txt
echo "  samples in ring: $(wc -l < /tmp/pc.txt)"
python3 - <<'PY'
import bisect, re, io, collections
INIT='/work/.local/pinyon-shift/.local/generated/default/pinyon_shift_init.cpp'
ents=[]
pat=re.compile(r'\{\s*(0x[0-9A-Fa-f]+)\s*,\s*([A-Za-z_]\w*)\s*\}')
with io.open(INIT,'r',encoding='utf-8',errors='replace') as f:
    for m in pat.finditer(f.read()):
        ents.append((int(m.group(1),16),m.group(2)))
ents.sort(); addrs=[e[0] for e in ents]
assert addrs, "address table empty"
def name(v):
    i=bisect.bisect_right(addrs,v)-1
    return ents[i][1] if i>=0 else '(none)'
rows=[]
for ln in io.open('/tmp/pc.txt'):
    p=ln.split()
    if len(p)==3: rows.append((int(p[0],16),int(p[1]),int(p[2],16)))
print(f"  resolved {len(rows)} samples; sanity check name(0x82CBB520) -> {name(0x82CBB520)}")
assert name(0x82CBB520)=='sub_82CBB520', "resolver is wrong"
cnt=collections.Counter(name(a) for a,_,_ in rows)
print(f"  distinct functions in ring: {len(cnt)}")
print()
print("  --- distinct functions, most frequent first (top 20) ---")
for n,c in cnt.most_common(20):
    print(f"    {c:4d}  {n}")
print()
print("  --- the 20 most recent samples, in order ---")
for a,i,b in rows[-20:]:
    print(f"    i={i:<4d} fn={a:08X} {name(a):24s} base={b:08X}")
PY
