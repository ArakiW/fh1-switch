#!/bin/bash
# Read the corrected instruments from the 'ctrl' run: the control-window comparison
# and the JOB-QUEUE dump that now checks the page's commit/protect bits.
set -u
S=/work/tools/Eden-Windows-v0.2.1-pgo/user/sdmc

echo "################ heartbeat: did the stride fix unblock it? ################"
echo "  alive lines: $(grep -c 'alive' "$S/fh1_trace.log")"
grep 'alive' "$S/fh1_trace.log" | tail -3
echo ""
echo "  (previous run: 13 beats in 300 s, with the probe scanning every page every beat)"

echo ""
echo "################ guest gap: control-window verdict ################"
grep -E 'GAP-PAGETABLE TOTALS' "$S/fh1_guest_gap.log" | tail -2
echo ""
grep -E 'POINTERS-TOTALS' "$S/fh1_guest_gap.log" | tail -3
echo ""
grep -E 'CHANCE-EXPECTED' "$S/fh1_guest_gap.log" | tail -2
echo ""
grep -E 'CONTROL expected' "$S/fh1_guest_gap.log" | tail -2
echo ""
echo "--- verdict lines ---"
grep -E 'SELFCHECK (NULL|POSITIVE|INCONCLUSIVE|FAIL)' "$S/fh1_guest_gap.log" | tail -3

echo ""
echo "################ JOB-QUEUE with the page-state check ################"
ln=$(grep -n 'JOB-QUEUE' "$S/fh1_waiter_search.log" 2>/dev/null | head -1 | cut -d: -f1)
if [ -n "$ln" ]; then
  sed -n "${ln},$((ln+19))p" "$S/fh1_waiter_search.log"
else
  echo "  (no JOB-QUEUE block)"
fi
echo ""
echo "  JOB-QUEUE blocks in log: $(grep -c 'JOB-QUEUE pass=' "$S/fh1_waiter_search.log" 2>/dev/null || echo 0)"

echo ""
echo "################ KeSetEvent census ################"
echo "  KeSetEvent/KeResetEvent lines: $(grep -cE 'KeSetEvent:|KeResetEvent:' "$S/fh1_trace.log")"
echo "  KEEVENT TOTAL lines:          $(grep -c 'KEEVENT TOTAL' "$S/fh1_trace.log")"
