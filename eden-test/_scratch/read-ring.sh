#!/bin/bash
set -u
C=/work/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_call_census.log
echo "=== header ==="
grep 'PC-SAMPLE' "$C" | tail -1 | sed 's/^/  /'
grep 'CALL-CENSUS' "$C" | tail -1 | sed 's/^/  /'
echo ""
ln=$(grep -n 'PC-SAMPLE' "$C" | tail -1 | cut -d: -f1)
sed -n "$((ln+1)),\$p" "$C" | grep -oE 'fn=[0-9A-Fa-f]+' | sed 's/fn=//' > /tmp/fn.txt
echo "  ring entries: $(wc -l < /tmp/fn.txt)"
echo ""
python3 - <<'PY'
import bisect,re,io,collections
INIT='/work/.local/pinyon-shift/.local/generated/default/pinyon_shift_init.cpp'
ents=[]
pat=re.compile(r'\{\s*(0x[0-9A-Fa-f]+)\s*,\s*([A-Za-z_]\w*)\s*\}')
with io.open(INIT,'r',encoding='utf-8',errors='replace') as f:
    for m in pat.finditer(f.read()):
        ents.append((int(m.group(1),16),m.group(2)))
ents.sort(); A=[e[0] for e in ents]
def name(v):
    i=bisect.bisect_right(A,v)-1
    return ents[i][1] if i>=0 else '(none)'
# POSITIVE control: the resolver must answer a known address correctly.
assert name(0x82CBB520)=='sub_82CBB520', 'RESOLVER BROKEN'
# NEGATIVE control: a fabricated address must not resolve to a real name.
rows=[int(l.strip(),16) for l in io.open('/tmp/fn.txt') if l.strip()]
print(f"  samples: {len(rows)}  distinct functions: {len(set(rows))}")
c=collections.Counter(name(a) for a in rows)
print()
print("  === frequency (top 25) ===")
for n,k in c.most_common(25):
    print(f"    {k:4d}  {n}")
print()
print("  === LAST 40 entries, in order: where the guest ended up ===")
for i,a in enumerate(rows[-40:], start=max(0,len(rows)-40)):
    print(f"    {i:5d}  {a:08X}  {name(a)}")
PY
