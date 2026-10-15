#!/bin/bash
set -u
S=/work/tools/Eden-Windows-v0.2.1-pgo/user/sdmc

echo "=== JOB-QUEUE header + its field block (exact) ==="
grep -n 'JOB-QUEUE' "$S/fh1_waiter_search.log" | head
echo ""
ln=$(grep -n 'JOB-QUEUE' "$S/fh1_waiter_search.log" | head -1 | cut -d: -f1)
if [ -n "$ln" ]; then
  sed -n "${ln},$((ln+18))p" "$S/fh1_waiter_search.log"
fi

echo ""
echo "=== is the REXKRNL_WARN-gated trace compiled in at all? ==="
echo "--- lines in fh1_trace.log by known REXKRNL/REXSYS tags ---"
grep -oE '^[A-Za-z][A-Za-z0-9_]* ' "$S/fh1_trace.log" 2>/dev/null | sort | uniq -c | sort -rn | head -20
echo ""
echo "--- any line mentioning KeSetEvent / KeResetEvent / xeKeSetEvent at all ---"
grep -cE 'KeSetEvent|KeResetEvent|xeKeSetEvent' "$S/fh1_trace.log"
echo ""
echo "--- does the trace log contain the NTWAIT / KS lines that DO come from the same file? ---"
grep -cE 'NTWAIT|KS ' "$S/fh1_trace.log"
echo ""
echo "=== is the heartbeat still running (alive count)? ==="
grep -c 'alive' "$S/fh1_trace.log"
grep 'alive' "$S/fh1_trace.log" | tail -2
