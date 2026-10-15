#!/bin/bash
set -u
S=/work/tools/Eden-Windows-v0.2.1-pgo/user/sdmc
F=$S/fh1_waiter_search.log
echo "=== HANDLE-TABLE dump ==="
awk '/HANDLE-TABLE/{buf=""} {buf=buf $0 "\n"} END{printf "%s", buf}' "$F"
echo ""
echo "=== blocks printed: $(grep -c 'HANDLE-TABLE base=' "$F") ==="
echo ""
echo "=== did the guest reach further this time? ==="
T=$S/fh1_trace.log
echo "  heartbeats: $(grep -c 'alive' "$T")"
echo "  host-internal sets: $(grep -c 'origin=host-internal' "$T")"
echo "  guest-import sets : $(grep -c 'origin=guest-import' "$T")"
echo "  queue event set   : $(grep -c '0x833165a0' "$T")"
echo ""
echo "=== where the guest ended up ==="
D=$(ls -1d /work/eden-test/runs/htable-* 2>/dev/null | tail -1)
E=$(ls -1 "$D"/eden_log.RUN.txt 2>/dev/null | tail -1)
[ -n "$E" ] && grep 'Unmapped Read32 @ 0x000000013' "$E" | tail -3 | cut -c1-90
