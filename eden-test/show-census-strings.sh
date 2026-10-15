#!/bin/bash
# show-census-strings.sh -- what exactly survives in the macro-off object?
#
# verify-census-symbols.sh reported "census strings: 1" for the OFF build.  Before that
# is called a failure or waved away, it has to be identified: the difference between
# "the log path survived in .rodata" (a real leak of the instrument) and "the symbol
# table contains this file's own name" (harmless) decides whether the off switch works.
set -u

OUT=/work/out/fh1-trace
for tag in off on; do
  obj="$OUT/census-$tag.o"
  [ -f "$obj" ] || { echo "missing $obj -- run verify-census-symbols.sh first"; exit 1; }
  echo "=== $tag: every printable run containing 'fh1_handle_census' ==="
  strings "$obj" | grep -n 'fh1_handle_census' | sed 's/^/  /'
  echo "=== $tag: which section is it in? ==="
  for s in .rodata .strtab .comment .debug_str; do
    if aarch64-none-elf-objdump -h "$obj" 2>/dev/null | grep -q "$s"; then
      n=$(aarch64-none-elf-objcopy -O binary --only-section="$s" "$obj" /tmp/sec.bin 2>/dev/null \
          && strings /tmp/sec.bin | grep -c 'fh1_handle_census')
      echo "  $s: $n match(es)"
    fi
  done
  echo ""
done
