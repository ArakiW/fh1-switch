#!/bin/bash
# Is the guest_gap tick symbol actually in the linked ELF, and is the log growing?
# Prints raw values; asserts nothing.
set -u
OUT=/work/out/fh1-trace
S=/work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh

echo "=== symbols in the ELF ==="
aarch64-none-elf-nm -C "$OUT/fh1-switch.elf" 2>/dev/null | grep -i 'guest_gap' || echo "  NONE"
echo ""
echo "=== ke_event_trace / KeSetEvent instrumentation present? ==="
aarch64-none-elf-nm -C "$OUT/fh1-switch.elf" 2>/dev/null | grep -i 'ke_event_trace' || echo "  NONE (static/inlined, expected)"
echo ""
echo "=== strings that only the new probe can emit ==="
for s in "GAP-PAGETABLE" "PTR-HIT" "POINTERS-TOTALS" "SELFCHECK FAIL: zero dwords" \
         "UNMAPPED: base is wrong" "KEEVENT TOTAL" "origin=guest-import" "origin=host-internal"; do
  if aarch64-none-elf-strings "$OUT/fh1-switch.elf" 2>/dev/null | grep -qF "$s"; then
    echo "  PRESENT  $s"
  else
    echo "  ABSENT   $s"
  fi
done
echo ""
echo "=== is the guest_gap object in the ELF? ==="
aarch64-none-elf-nm -C "$OUT/guest_gap.o" 2>/dev/null | grep -i 'guest_gap' || echo "  NONE in guest_gap.o"
echo ""
echo "=== does main.o reference it? ==="
aarch64-none-elf-nm -C "$OUT/main.o" 2>/dev/null | grep -i 'guest_gap' || echo "  main.o does NOT reference it"
echo ""
echo "=== live log sizes on the host mount (0 == nothing written) ==="
ls -l /work/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_guest_gap.log \
      /work/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_trace.log 2>/dev/null
