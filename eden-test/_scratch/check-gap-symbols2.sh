#!/bin/bash
# Redo the symbol/string check WITHOUT swallowing tool errors.
#
# The previous version piped nm/strings through `2>/dev/null` and `|| echo NONE`,
# so a missing tool or a missing file produced exactly the same output as a missing
# symbol.  It reported "ALL ABSENT" for a build that was demonstrably writing 37 KB
# to the probe's own log, which is impossible.  This version prints the raw exit
# status and byte counts first, then the result, and it separates "tool failed"
# from "symbol absent".
set -u
OUT=/work/out/fh1-trace
ELF="$OUT/fh1-switch.elf"

echo "=== preconditions (print raw values, no assertions) ==="
ls -l "$OUT/fh1-switch.elf" "$OUT/fh1-switch.nro" "$OUT/guest_gap.o" "$OUT/main.o" 2>&1
echo ""
for t in aarch64-none-elf-nm aarch64-none-elf-strings; do
  p=$(command -v "$t" 2>/dev/null)
  echo "  $t -> ${p:-NOT-ON-PATH}"
done
echo ""

if [ ! -f "$ELF" ]; then
  echo "TOOL FAILED: $ELF does not exist; every later NONE would be meaningless."
  exit 1
fi
if ! command -v aarch64-none-elf-nm >/dev/null 2>&1; then
  echo "TOOL FAILED: aarch64-none-elf-nm not on PATH; aborting rather than reporting NONE."
  exit 1
fi

echo "=== nm on guest_gap.o, ALL lines mentioning 'gap' (raw) ==="
aarch64-none-elf-nm -C "$OUT/guest_gap.o" 2>&1 | grep -i gap
echo "  [nm exit=$?, grep exit=$?]"
echo ""
echo "=== nm on guest_gap.o, total symbol count (raw) ==="
aarch64-none-elf-nm -C "$OUT/guest_gap.o" 2>&1 | wc -l
echo ""
echo "=== nm on main.o, U (undefined) symbols containing 'gap' ==="
aarch64-none-elf-nm -C "$OUT/main.o" 2>&1 | grep -i ' U .*gap'
echo "  [done]"
echo ""
echo "=== strings scan: how many strings total, and do any appear? ==="
nstr=$(aarch64-none-elf-strings "$ELF" 2>/dev/null | wc -l)
echo "  total strings in ELF: $nstr"
for s in "GAP-PAGETABLE" "PTR-HIT" "POINTERS-TOTALS" "KEEVENT TOTAL" "origin=guest-import" "JOB-QUEUE"; do
  c=$(aarch64-none-elf-strings "$ELF" 2>/dev/null | grep -cF "$s")
  echo "  count($s) = $c"
done
echo ""
echo "=== same check against guest_gap.o, where the strings must live ==="
aarch64-none-elf-strings "$OUT/guest_gap.o" 2>/dev/null | grep -E "GAP-PAGETABLE|PTR-HIT|POINTERS-TOTALS" | head -5
echo "  [done]"
