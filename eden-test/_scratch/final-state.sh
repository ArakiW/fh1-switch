#!/bin/bash
# Final consolidated state for the run.  Everything read from the container: a
# Windows-side directory listing reports stale sizes for files the emulator is
# actively writing.
set -u
S=/work/tools/Eden-Windows-v0.2.1-pgo/user/sdmc
T=$S/fh1_trace.log
echo "=== progress ==="
echo "  heartbeats (alive) : $(grep -c 'alive' "$T")"
grep 'alive' "$T" | tail -1
echo ""
echo "=== call census (hook presence is artifact-verified: U in recomp.72.o) ==="
tail -7 "$S/fh1_call_census.log" 2>/dev/null || echo "  (none)"
echo ""
echo "=== KeSetEvent split: host-internal vs guest-import ==="
echo "  total lines      : $(grep -cE 'KeSetEvent|KeResetEvent' "$T")"
echo "  host-internal    : $(grep -c 'origin=host-internal' "$T")"
echo "  guest-import     : $(grep -c 'origin=guest-import' "$T")"
echo "  queue event 0x833165A0 set : $(grep -c '0x833165a0' "$T")"
echo ""
echo "=== job queue: every block, count and the last busy verdict ==="
echo "  blocks: $(grep -c 'JOB-QUEUE pass=' "$S/fh1_waiter_search.log" 2>/dev/null || echo 0)"
grep -A1 'JOB-QUEUE pass=' "$S/fh1_waiter_search.log" 2>/dev/null | grep PAGESTATE | tail -2
grep '+32' "$S/fh1_waiter_search.log" 2>/dev/null | tail -3
echo ""
echo "=== guest gap verdict ==="
grep -E 'GAP-PAGETABLE TOTALS' "$S/fh1_guest_gap.log" 2>/dev/null | tail -1
grep -E 'CONTROL expected' "$S/fh1_guest_gap.log" 2>/dev/null | tail -1
grep -E 'SELFCHECK (NULL|POSITIVE|INCONCLUSIVE)' "$S/fh1_guest_gap.log" 2>/dev/null | tail -1
echo ""
echo "=== where did the host place view0 pages, and what did the guest ask for? ==="
grep 'MMAN place addr=0x13' "$T" | tail -3
echo "  ... count of view0 placements: $(grep -c 'MMAN place addr=0x13' "$T")"
grep -c 'AR collapse?' "$T" | sed 's/^/  AR-collapse requests: /'
echo ""
echo "=== the top 5 host-internal set sites (who is spinning) ==="
grep -E 'KeSetEvent|KeResetEvent' "$T" | sed -E 's/.*origin=([a-z-]+).*lr=([^ ]+).*/\1 \2/' | sort | uniq -c | sort -rn | head -5
