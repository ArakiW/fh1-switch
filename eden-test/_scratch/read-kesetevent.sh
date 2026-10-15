#!/bin/bash
set -u
T=/work/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_trace.log

echo "=== first 10 KeSetEvent/KeResetEvent lines, verbatim ==="
grep -E 'KeSetEvent|KeResetEvent' "$T" | head -10
echo ""
echo "=== last 5 ==="
grep -E 'KeSetEvent|KeResetEvent' "$T" | tail -5
echo ""
echo "=== KEEVENT TOTAL line (the budget/total footer) ==="
grep 'KEEVENT TOTAL' "$T"
echo ""
echo "=== how many set the QUEUE event 0x833165A0 or the busy flag's owner? ==="
echo "  0x833165a0 : $(grep -c '0x833165a0' "$T")"
echo "  0x833165b0 : $(grep -c '0x833165b0' "$T")"
echo ""
echo "=== distinct guest event addresses being set, top 15 ==="
grep -oE 'guest=0x[0-9a-f]+' "$T" | sort | uniq -c | sort -rn | head -15
echo ""
echo "=== distinct (origin, lr) pairs, top 20 ==="
grep -E 'KeSetEvent|KeResetEvent' "$T" | sed -E 's/.*origin=([a-z-]+).*lr=([^ ]+).*/\1 \2/' | sort | uniq -c | sort -rn | head -20
