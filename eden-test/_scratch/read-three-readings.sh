#!/bin/bash
# Read the three decisive readings from the live run.
#
# Must run in the container: a Windows-side directory listing reports a STALE size
# for a file the emulator is actively writing (it showed 0 B for a file that had
# 37,782 B).  So everything here is read through the container mount.
set -u
S=/work/tools/Eden-Windows-v0.2.1-pgo/user/sdmc

echo "################ 1. GUEST GAP: host page-table truth ################"
if [ -s "$S/fh1_guest_gap.log" ]; then
  echo "--- GAP-PAGETABLE TOTALS (last occurrence) ---"
  grep 'GAP-PAGETABLE TOTALS' "$S/fh1_guest_gap.log" | tail -3
  echo ""
  echo "--- POINTERS-TOTALS (last 3) ---"
  grep 'POINTERS-TOTALS' "$S/fh1_guest_gap.log" | tail -3
  echo ""
  echo "--- SELFCHECK verdict lines (last 3) ---"
  grep -E 'SELFCHECK (PASS|FAIL)' "$S/fh1_guest_gap.log" | tail -3
  echo ""
  echo "--- first 12 PTR-HIT lines ---"
  grep 'PTR-HIT' "$S/fh1_guest_gap.log" | head -12
  echo ""
  echo "--- distinct hit target values (top 15) ---"
  grep 'PTR-HIT' "$S/fh1_guest_gap.log" | sed 's/.*value=\([0-9A-Fa-f]*\).*/\1/' | sort | uniq -c | sort -rn | head -15
else
  echo "  fh1_guest_gap.log is empty"
fi

echo ""
echo "################ 2. JOB QUEUE: busy flag terminal state ################"
if [ -s "$S/fh1_waiter_search.log" ]; then
  grep 'JOB-QUEUE' "$S/fh1_waiter_search.log" | tail -2
  echo ""
  echo "--- last complete field dump ---"
  awk '/JOB-QUEUE pass=/{buf=""} {buf=buf $0 "\n"} END{printf "%s", buf}' "$S/fh1_waiter_search.log" | tail -20
else
  echo "  fh1_waiter_search.log is empty"
fi

echo ""
echo "################ 3. KeSetEvent / KeResetEvent with guest lr ################"
echo "--- totals line ---"
grep 'KEEVENT TOTAL' "$S/fh1_trace.log" | tail -2
echo ""
echo "--- distinct (origin, lr) pairs, top 20 by count ---"
grep -oE 'origin=[a-z-]+ .*lr=[0-9a-fxno-]+' "$S/fh1_trace.log" 2>/dev/null | head -0
grep -E 'KeSetEvent:|KeResetEvent:' "$S/fh1_trace.log" \
  | sed -E 's/.*origin=([a-z-]+).*lr=([^ ]+).*/\1 lr=\2/' | sort | uniq -c | sort -rn | head -20
echo ""
echo "--- first 8 raw KeSetEvent/KeResetEvent lines ---"
grep -E 'KeSetEvent:|KeResetEvent:' "$S/fh1_trace.log" | head -8
