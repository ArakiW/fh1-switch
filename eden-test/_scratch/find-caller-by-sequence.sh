#!/bin/bash
# sub_8240A848 has zero direct call sites, so the static call graph cannot name its
# caller (and static reachability is useless here anyway: 36,941 of 76,502 recompiled
# functions have no inbound static edge).  The PC sampler records entries in ORDER, so
# the predecessor of sub_8240A848 in that sequence IS its caller.
set -u
C=/work/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_call_census.log
ln=$(grep -n 'PC-SAMPLE' "$C" | tail -1 | cut -d: -f1)
sed -n "$((ln+1)),\$p" "$C" | grep -oE 'fn=[A-Za-z_0-9]+' | sed 's/fn=//' > /tmp/seq.txt
echo "  ring length: $(wc -l < /tmp/seq.txt)"
echo ""
echo "=== is sub_8240A848 in the ring at all? ==="
echo "  occurrences: $(grep -c '^sub_8240A848$' /tmp/seq.txt || true)"
echo ""
echo "=== +/-6 around every occurrence ==="
n=$(grep -n '^sub_8240A848$' /tmp/seq.txt | head -1 | cut -d: -f1)
if [ -z "$n" ]; then echo "  NOT PRESENT -- the frame is never entered"; else
  grep -n '^sub_8240A848$' /tmp/seq.txt | cut -d: -f1 | head -3 | while read -r p; do
    echo "  --- occurrence at index $p ---"
    s=$((p-7)); [ "$s" -lt 1 ] && s=1
    sed -n "${s},$((p+6))p" /tmp/seq.txt | nl -ba -v"$s" | sed 's/^/      /'
    echo ""
  done
fi
echo "=== the same for sub_8240A7E8 (one level up, has 4 direct callers) ==="
grep -n '^sub_8240A7E8$' /tmp/seq.txt | cut -d: -f1 | head -1 | while read -r p; do
  s=$((p-6)); [ "$s" -lt 1 ] && s=1
  echo "  --- around index $p ---"
  sed -n "${s},$((p+5))p" /tmp/seq.txt | nl -ba -v"$s" | sed 's/^/      /'
}
echo ""
echo "=== the chain members, for reference ==="
for f in sub_82CC6478 sub_82CC6250 sub_82CBB4D0 sub_824683B0 sub_824090B0 sub_82A7E6B0; do
  printf "  %-16s %s\n" "$f" "$(grep -c "^$f\$" /tmp/seq.txt || true)"
done
