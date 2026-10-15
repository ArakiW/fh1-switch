#!/bin/bash
# One measurement: the guest spins instead of yielding.
# 13,485 host-internal lock wakeups but only 5 heartbeats in a 300-second run means the
# title loop is being outrun by the guest's own tight loop, not by a probe.
set -u
S=/work/tools/Eden-Windows-v0.2.1-pgo/user/sdmc
T=$S/fh1_trace.log
D=$(ls -1d /work/eden-test/runs/census2-* 2>/dev/null | tail -1)
echo "run dir: $D"
echo ""
echo "=== heartbeats vs lock wakeups (the starvation ratio) ==="
hb=$(grep -c 'alive' "$T"); ks=$(grep -c 'origin=host-internal' "$T")
echo "  heartbeats        : $hb"
echo "  host-internal sets: $ks"
echo "  sets per heartbeat: $((ks / (hb>0?hb:1)))"
echo ""
echo "=== Eden ran the full timeout? ==="
F="$D/eden_log.RUN.txt"
[ -f "$F" ] || F=$(ls -1 /work/eden-test/runs/census2-*/eden_log.RUN.txt 2>/dev/null | tail -1)
if [ -n "$F" ] && [ -f "$F" ]; then
  last=$(grep -oE '^\[ *[0-9]+\.[0-9]+\]' "$F" | tail -1)
  echo "  last Eden timestamp: $last"
  echo "  total fault lines  : $(grep -c 'Unmapped' "$F")"
  echo ""
  echo "=== last 6 faults, raw (where the guest ended up) ==="
  grep 'Unmapped' "$F" | tail -6 | cut -c1-100
  echo ""
  echo "=== the deepest +4 sweep: page count and span ==="
  grep -oE 'Unmapped (Read|Write)[0-9]+ @ 0x000000013[0-9A-Fa-f]+' "$F" \
    | sed 's/.*0x13//' | sed 's/0000//' | cut -c1-4 | sort | uniq -c | sort -rn | head -5 \
    | sed 's/^/    page 0x13??&00  /'
fi
