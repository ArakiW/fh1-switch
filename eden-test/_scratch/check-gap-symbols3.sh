#!/bin/bash
# The binutils check, done with the toolchain actually on PATH.
#
# Both earlier versions of this check were invalid and both "passed":
#   * the first piped nm/strings through 2>/dev/null and `|| echo NONE`, so a
#     missing tool printed exactly what a missing symbol prints;
#   * the earlier "macro OFF means zero symbols" verification was run in a bare
#     `docker run bash` where aarch64-none-elf-nm is not on PATH, so nm produced no
#     output and grep found nothing.  That was recorded as a passing check when no
#     check had run.
#
# This version exports the toolchain, verifies each tool runs, and prints raw counts.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"

OUT=/work/out/fh1-trace
ELF="$OUT/fh1-switch.elf"
rc=0

for t in aarch64-none-elf-nm aarch64-none-elf-strings; do
  p=$(command -v "$t" 2>/dev/null)
  if [ -z "$p" ]; then echo "TOOL FAILED: $t not on PATH"; rc=1; else echo "tool ok: $t -> $p"; fi
done
[ "$rc" -ne 0 ] && exit 1

echo ""
echo "=== A. probe strings must be IN the linked ELF ==="
total=$(aarch64-none-elf-strings "$ELF" 2>/dev/null | wc -l)
echo "  total strings in ELF: $total"
for s in "GAP-PAGETABLE" "PTR-HIT" "POINTERS-TOTALS" \
         "SELFCHECK FAIL: zero dwords" "UNMAPPED: base is wrong" \
         "JOB-QUEUE" "busy@" \
         "KEEVENT TOTAL" "origin=guest-import" "origin=host-internal" "BUDHIT"; do
  c=$(aarch64-none-elf-strings "$ELF" 2>/dev/null | grep -cF "$s")
  if [ "$c" -gt 0 ]; then echo "  PRESENT($c)  $s"; else echo "  ABSENT       $s   <-- missing"; rc=1; fi
done

echo ""
echo "=== B. guest_gap::tick must be a defined symbol reachable from main.o ==="
aarch64-none-elf-nm -C "$OUT/guest_gap.o" 2>/dev/null | grep -i 'guest_gap::tick' | sed 's/^/  DEF  /'
aarch64-none-elf-nm -C "$OUT/main.o"   2>/dev/null | grep -i 'guest_gap::tick' | sed 's/^/  REF  /'

echo ""
echo "=== C. NEGATIVE CONTROL: a string that must NOT exist ==="
for s in "THIS_STRING_MUST_NOT_BE_IN_THE_BINARY_XYZ"; do
  c=$(aarch64-none-elf-strings "$ELF" 2>/dev/null | grep -cF "$s")
  if [ "$c" -eq 0 ]; then echo "  correctly absent: $s"; else echo "  CONTROL FAILED: fabricated string found"; rc=1; fi
done

echo ""
echo "=== D. macro-OFF object really has zero fh1_guest_gap symbols ==="
OFF=/work/out/fh1-trace/syntaxcheck-fh1_guest_gap_probe.o
if [ -f "$OFF" ]; then
  n_all=$(aarch64-none-elf-nm -C "$OFF" 2>/dev/null | wc -l)
  n_gap=$(aarch64-none-elf-nm -C "$OFF" 2>/dev/null | grep -ci 'guest_gap' || true)
  echo "  symbols total: $n_all   matching 'guest_gap': $n_gap   size: $(stat -c%s "$OFF") B"
  if [ "$n_gap" -eq 0 ]; then echo "  ok: no guest_gap symbols in the macro-OFF object"; else echo "  FAIL"; rc=1; fi
else
  echo "  (macro-OFF object not built in this session; rebuild it to check)"
fi

echo ""
if [ "$rc" -eq 0 ]; then echo "CHECK PASS"; else echo "CHECK FAIL"; fi
exit "$rc"
