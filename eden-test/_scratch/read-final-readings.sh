#!/bin/bash
# Read the two readings that were lost to PowerShell variable expansion.
set -u
S=/work/tools/Eden-Windows-v0.2.1-pgo/user/sdmc
C="$S/fh1_call_census.log"
T="$S/fh1_trace.log"

echo "===== WALK (is the +4 walker sub_82F12558?) ====="
grep -E 'WALK calls=|WALK last read' "$C" 2>/dev/null | tail -4
echo "  blocks: $(grep -c 'WALK calls=' "$C" 2>/dev/null || echo 0)"

echo ""
echo "===== PC-SAMPLE header ====="
grep 'PC-SAMPLE' "$C" 2>/dev/null | tail -2

echo ""
echo "===== PC ring: the LAST 30 entries, in order (names are compile-time strings) ====="
ln=$(grep -n 'PC-SAMPLE' "$C" 2>/dev/null | tail -1 | cut -d: -f1)
if [ -n "$ln" ]; then
  sed -n "$((ln+1)),\$p" "$C" | grep -oE 'fn=[A-Za-z_0-9]+' | sed 's/fn=//' > /tmp/fnn.txt
  echo "  ring entries: $(wc -l < /tmp/fnn.txt)"
  echo "  --- most frequent ---"
  sort /tmp/fnn.txt | uniq -c | sort -rn | head -15 | sed 's/^/    /'
  echo "  --- last 30, in order ---"
  tail -30 /tmp/fnn.txt | nl -ba | sed 's/^/    /'
else
  echo "  (no PC-SAMPLE line)"
fi

echo ""
echo "===== progress + events ====="
echo "  heartbeats        : $(grep -c 'alive' "$T")"
echo "  guest-import sets : $(grep -c 'origin=guest-import' "$T")"
echo "  host-internal sets: $(grep -c 'origin=host-internal' "$T")"
echo "  all_indirect      : $(grep 'CALL-CENSUS' "$C" 2>/dev/null | tail -1)"
echo "  queue event 0x833165A0 set: $(grep -c '0x833165a0' "$T")"

echo ""
echo "===== NTVAM: every line, is asked_base ever != gave_base? ====="
grep -c 'NTVAM recon' "$T" | sed 's/^/  lines: /'
grep 'NTVAM recon' "$T" | awk '{
  for(i=1;i<=NF;i++){ if($i ~ /^asked_base=/){split($i,a,"=");ab=a[2]}
                    if($i ~ /^gave_base=/){split($i,b,"=");gb=b[2]} }
  if(ab != gb && ab != "00000000") print "  MISMATCH asked="ab" gave="gb
}' | head -10
echo "  (no MISMATCH lines above = the guest always got exactly the base it asked for)"
