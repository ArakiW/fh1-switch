#!/bin/bash
# Read the live call census.  Container-side read: a Windows-side listing reported 0 B
# for a file the emulator was actively writing and actually had 37 KB on disk.
set -u
S=/work/tools/Eden-Windows-v0.2.1-pgo/user/sdmc
echo "=== sizes (container view) ==="
ls -l "$S/fh1_call_census.log" "$S/fh1_trace.log" 2>/dev/null
echo ""
if [ -s "$S/fh1_call_census.log" ]; then
  echo "=== last CALL-CENSUS block ==="
  awk '/CALL-CENSUS/{buf=""} {buf=buf $0 "\n"} END{printf "%s", buf}' "$S/fh1_call_census.log"
  echo ""
  echo "=== blocks printed: $(grep -c 'CALL-CENSUS' "$S/fh1_call_census.log") ==="
else
  echo "  (call census log empty -- the run in flight predates the new binary?)"
  echo "  NRO on disk: $(ls -l /work/out/fh1-trace/fh1-switch.nro | awk '{print $5, $6, $7, $8}')"
fi
echo ""
echo "=== heartbeats so far ==="
grep -c 'alive' "$S/fh1_trace.log" 2>/dev/null
grep 'alive' "$S/fh1_trace.log" 2>/dev/null | tail -2
