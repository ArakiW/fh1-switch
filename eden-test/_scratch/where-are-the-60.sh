#!/bin/bash
# Where do the 60 unresolved sampler addresses fall relative to the init table's
# last entry?  The table covers 0x823E0000..0x831EF590; the dispatcher's thunk reserve
# is a separate region.  If the 60 sit above the table, they are thunks.
set -u
C=/work/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_call_census.log
ln=$(grep -n 'PC-SAMPLE' "$C" | tail -1 | cut -d: -f1)
sed -n "$((ln+1)),\$p" "$C" | grep -oE 'fn=[0-9A-Fa-f]+' | sed 's/fn=//' | sort | uniq -c | sort -rn > /tmp/all.txt
echo "=== distinct sampled addresses, most frequent first ==="
cat /tmp/all.txt | head -12
echo ""
echo "=== the 60 unresolved ones, and where they sit ==="
awk '{a=strtonum("0x"$2); if (a < 0x823E0000 || a > 0x831EF590) print $1, $2}' /tmp/all.txt | head -20
echo ""
python3 - <<'PY'
rows=[]
for ln in open('/tmp/all.txt'):
    c,a=ln.split()
    rows.append((int(c),int(a,16)))
lo,hi=0x823E0000,0x831EF590
inside=[(c,a) for c,a in rows if lo<=a<=hi]
out=[(c,a) for c,a in rows if not (lo<=a<=hi)]
print(f"  distinct addresses total : {len(rows)}")
print(f"  inside init table range : {len(inside)}")
print(f"  OUTSIDE init table range: {len(out)}   (sum of counts: {sum(c for c,_ in out)})")
if out:
    print(f"  lowest outside  : {min(a for _,a in out):#010x}")
    print(f"  highest outside : {max(a for _,a in out):#010x}")
    print(f"  init table top  : {hi:#010x}")
    # POSITIVE control: a known-good address must be classified INSIDE
    assert (1,0x82CBB520) not in out, "control failed"
    print("  POSITIVE CONTROL ok: 0x82CBB520 would classify as inside")
    # NEGATIVE control: 0 must be outside
    assert (1,0) in out, "control failed"
    print("  NEGATIVE CONTROL ok: 0x0 classifies as outside")
PY
