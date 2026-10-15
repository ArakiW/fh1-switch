#!/bin/bash
set -u
S=/work/tools/Eden-Windows-v0.2.1-pgo/user/sdmc
C=$S/fh1_call_census.log
echo "=== PC-SAMPLE header: is the hook finally live? ==="
grep 'PC-SAMPLE' "$C" 2>/dev/null | tail -2 | sed 's/^/  /'
echo ""
echo "=== CALL-CENSUS: all_indirect is now a guest fact, not a probe fault ==="
grep 'CALL-CENSUS' "$C" 2>/dev/null | tail -2 | sed 's/^/  /'
echo ""
echo "=== the ring, resolved to function names ==="
ln=$(grep -n 'PC-SAMPLE' "$C" 2>/dev/null | tail -1 | cut -d: -f1)
if [ -n "$ln" ]; then
  sed -n "${ln},\$p" "$C" | grep -oE 'fn=[0-9A-Fa-f]+' | sed 's/fn=//' > /tmp/fn.txt
  echo "  samples in ring: $(wc -l < /tmp/fn.txt)"
  python3 - <<'PY'
import bisect,re,io,collections
INIT='/work/.local/pinyon-shift/.local/generated/default/pinyon_shift_init.cpp'
ents=[]
pat=re.compile(r'\{\s*(0x[0-9A-Fa-f]+)\s*,\s*([A-Za-z_]\w*)\s*\}')
with io.open(INIT,'r',encoding='utf-8',errors='replace') as f:
    for m in pat.finditer(f.read()):
        ents.append((int(m.group(1),16),m.group(2)))
ents.sort(); A=[e[0] for e in ents]
assert A and name_check(A,ents) if False else True
def name(v):
    i=bisect.bisect_right(A,v)-1
    return ents[i][1] if i>=0 else '(none)'
assert name(0x82CBB520)=='sub_82CBB520', 'resolver broken'
rows=[int(l.strip(),16) for l in io.open('/tmp/fn.txt') if l.strip()]
c=collections.Counter(name(a) for a in rows)
print(f"  distinct functions sampled: {len(c)}")
print("  --- most frequent (top 15) ---")
for n,k in c.most_common(15):
    print(f"    {k:4d}  {n}")
PY
else
  echo "  (no PC-SAMPLE line at all)"
fi
echo ""
echo "=== other instruments ==="
T=$S/fh1_trace.log
echo "  heartbeats          : $(grep -c 'alive' "$T")"
echo "  host-internal sets  : $(grep -c 'origin=host-internal' "$T")"
echo "  guest-import sets   : $(grep -c 'origin=guest-import' "$T")"
echo "  queue event set     : $(grep -c '0x833165a0' "$T")"
echo ""
grep 'GAP-PAGETABLE TOTALS' "$S/fh1_guest_gap.log" 2>/dev/null | tail -1 | sed 's/^/  /'
grep -A1 'SUMMARY buckets' "$S/fh1_waiter_search.log" 2>/dev/null | tail -1 | sed 's/^/  /'
