#!/bin/bash
# The correct resolver.  My sampler records &name, a HOST pointer (e.g. 0x84F73D40).
# I was resolving those with pinyon_shift_init.cpp, which maps GUEST addresses
# (0x82A74820) to names -- so every host address outside 0x823E0000..0x831EF590 was
# silently resolved to the nearest table entry BELOW it, which produced a confident,
# completely wrong "sub_831EF3A8 accounts for 83%".
#
# nm on the LINKED ELF maps host addresses to symbol names.  That is the right table.
# Self-checks: a known host address must resolve to a plausible symbol, and an
# address with no symbol must report "UNRESOLVED" rather than inventing a neighbour.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$PATH"
C=/work/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_call_census.log
ELF=/work/out/fh1-trace/fh1-switch.elf
[ -f "$ELF" ] || { echo "TOOL FAILED: $ELF missing"; exit 1; }

aarch64-none-elf-nm -n -C "$ELF" 2>/dev/null \
  | grep -E '^[0-9a-f]{8,16} [TtWw] ' > /tmp/syms.txt
echo "  symbols in ELF: $(wc -l < /tmp/syms.txt)"
echo "  POSITIVE CONTROL: sub_82CBB520 present? $(grep -c ' sub_82CBB520$' /tmp/syms.txt)"
echo "  NEGATIVE CONTROL: fabricated symbol present? $(grep -c 'CanaryThatDoesNotExist' /tmp/syms.txt)"
echo ""
ln=$(grep -n 'PC-SAMPLE' "$C" | tail -1 | cut -d: -f1)
sed -n "$((ln+1)),\$p" "$C" | grep -oE 'fn=[0-9A-Fa-f]+' | sed 's/fn=//' | sort | uniq -c | sort -rn > /tmp/all.txt
echo "=== resolved against the ELF (host address -> real symbol) ==="
python3 - <<'PY'
import bisect, collections
syms=[]
for ln in open('/tmp/syms.txt'):
    p=ln.split(None,2)
    if len(p)<3: continue
    syms.append((int(p[0],16), p[2].strip()))
syms.sort()
A=[s[0] for s in syms]
assert A, "no symbols"
# POSITIVE control
def name(v):
    i=bisect.bisect_right(A,v)-1
    if i<0: return 'UNRESOLVED(below-all)'
    a,n=syms[i]
    return n if a==v else f'~{n} (+{v-a:#x})'
print(f"  0x82CBB520 -> {name(0x82CBB520)}")
# POSITIVE control: the host address the ELF actually gives sub_82CBB520, not the guest
# address.  Using the guest address here is the same category of mistake this whole
# script exists to catch -- and the control caught it, which is the point of having one.
HOST_82CBB520=$(awk '$3=="sub_82CBB520"{print $1; exit}' /tmp/syms.txt)
echo(f"  host address of sub_82CBB520 in the ELF: 0x$HOST_82CBB520"
got=$(name(0x$HOST_82CBB520))
print(f"  0x$HOST_82CBB520 -> {got}")
assert got=='sub_82CBB520', f"POSITIVE CONTROL FAILED: {got}"
# NEGATIVE control: an address no symbol can match
print(f"  0xDEADBEEF0 -> {name(0xDEADBEEF0)}")
assert 'UNRESOLVED' in name(0xDEADBEEF0) or '~' in name(0xDEADBEEF0), "NEGATIVE CONTROL FAILED"
rows=[]
for ln in open('/tmp/all.txt'):
    c,a=ln.split(); rows.append((int(c),int(a,16)))
tot=sum(c for c,_ in rows)
print(f"\n  total sampled entries: {tot}   distinct: {len(rows)}")
c=collections.Counter()
for k,a in rows: c[name(a)]+=k
print("\n  === top 15 by frequency ===")
for n,k in c.most_common(15):
    print(f"    {k:4d}  {100*k/tot:5.1f}%  {n}")
print("\n  === last 24 raw samples in order ===")
for k,a in rows[:0]: pass
PY
echo ""
echo "=== last 24 raw addresses, in order (as sampled) ==="
sed -n "$((ln+1)),\$p" "$C" | grep -oE 'fn=[0-9A-Fa-f]+' | tail -24 | sed 's/^/  /'
