#!/bin/bash
# 38 requests, 27 placements.  Which 11 were refused, and what distinguishes them?
# Every AR-collapse line carries the request; every MMAN place line carries the grant.
# Match them up on the address and read the raw fields rather than inferring.
set -u
T=/work/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_trace.log
echo "=== every AR-collapse request, in order ==="
grep -n 'AR collapse' "$T" | sed 's/.*| //' | cat -n | sed 's/^/  /'
echo ""
echo "=== every MMAN place into view0 (0x13xxxxxxx), in order ==="
grep -n 'MMAN place addr=0x13' "$T" | sed 's/.*MMAN place //' | cat -n | sed 's/^/  /'
echo ""
echo "=== budget line: the arena cap and how much was used ==="
grep 'budget used' "$T" | tail -3 | sed 's/^/  /'
echo ""
echo "=== the guest addresses the requests named, unique and counted ==="
grep -oE 'asked low=0x[0-9A-Fa-f]+ high=0x[0-9A-Fa-f]+ size=0x[0-9A-Fa-f]+' "$T" \
  | sort | uniq -c | sort -rn | sed 's/^/  /'
