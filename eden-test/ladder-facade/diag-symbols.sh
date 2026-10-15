#!/bin/bash
# Raw diagnostic: what do the facade archives actually contain?
# The previous attempt filtered nm output on an archive with positional
# assumptions and produced self-contradictory numbers (xmedia 2902
# __imp__sub_*, speech 0). Print the raw shape first, decide second.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
FAC=/work/out/fh1-facade

A="$FAC/librex-facade-xmedia.a"
echo "=== nm output shape (first 25 raw lines) ==="
aarch64-none-elf-nm --defined-only "$A" 2>&1 | head -25
echo ""
echo "=== lines mentioning sub_88050000 (any position) ==="
aarch64-none-elf-nm --defined-only "$A" 2>/dev/null | grep -n 'sub_88050000' | head -10
echo ""
echo "=== count by exact symbol name, sub_* only ==="
aarch64-none-elf-nm --defined-only "$A" 2>/dev/null \
  | awk 'NF>=3 && $NF ~ /^sub_[0-9A-Fa-f]+$/ {c[$NF]=1} END {print "distinct bare sub_*: " length(c)}'
aarch64-none-elf-nm --defined-only "$A" 2>/dev/null \
  | awk 'NF>=3 && $NF ~ /^__imp__sub_[0-9A-Fa-f]+$/ {c[$NF]=1} END {print "distinct __imp__sub_*: " length(c)}'
echo ""
echo "=== type-letter histogram keyed on LAST field (robust) ==="
aarch64-none-elf-nm --defined-only "$A" 2>/dev/null \
  | awk 'NF>=3 {t=$(NF-1); c[t]++} END {for (k in c) printf "  type %-3s %8d\n", k, c[k]}'
echo ""
echo "=== does a single member object show both names? ==="
MEM=$(aarch64-none-elf-ar t "$A" | head -1)
echo "first member: $MEM"
rm -rf /tmp/mem && mkdir -p /tmp/mem && cd /tmp/mem || exit 1
aarch64-none-elf-ar x "$A" "$MEM" 2>/dev/null
aarch64-none-elf-nm --defined-only "$MEM" 2>/dev/null | grep -E 'sub_880' | head -12
echo "DONE"
