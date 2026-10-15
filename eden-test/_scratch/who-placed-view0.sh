#!/bin/bash
# Who asked the host to back guest-virtual 0x30000000..0x30023FFF?
#
# Facts to reconcile:
#   * the host placed 36 contiguous view0 pages at its bottom = guest 0x30000000-0x30023FFF
#   * the guest's only large reservation is 0x2E000000 + 0x02000000, ending at 0x30000000
#   * every NtAlloc in the trace is at 0x40000000 / 0x40100000 / 0x2E000000+n*0x1000
#   * NOTHING is allocated at 0x30000000, yet the host placed it
# So the placement came from a path other than NtAllocateVirtualMemory.  This prints
# the interleaving of the MMAN place lines against every other trace line that has a
# sequence position, so the trigger is visible rather than guessed.
set -u
T=/work/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_trace.log

echo "=== every MMAN place into the view0 window (0x13xxxxxxx), in order ==="
grep -n 'MMAN place' "$T" | grep 'addr=0x13' | head -40
echo ""
echo "=== every line mentioning 0x30000000 / 2E000000 in any form ==="
grep -nE '30000000|2E000000|2e000000' "$T" | head -30
echo ""
echo "=== all NtAlloc requests, verbatim (guest *base, guest *size) ==="
grep -n 'NtAlloc guest' "$T"
echo ""
echo "=== what non-MMAN, non-NtAlloc tags exist in the trace? ==="
grep -oE '^[A-Za-z][A-Za-z0-9_]*' "$T" 2>/dev/null | sort | uniq -c | sort -rn | head -20
echo ""
echo "=== MMAN lines that are NOT 'place' (view registration, budget, failures) ==="
grep -n 'MMAN' "$T" | grep -v 'MMAN place' | head -30
