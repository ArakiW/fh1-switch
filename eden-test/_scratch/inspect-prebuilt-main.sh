#!/bin/bash
# What exactly is missing from the lost entry TU?
#
# The object out/fh1-slim-extdata/fh1_switch_main.o is a 2026-09-30 build of
# fh1_switch_main_extdata.cpp that linked successfully. Its symbol table, with
# sizes, is the best surviving description of what that translation unit defined.
#
# This decides whether a reconstruction is a 200-line job or a 900-line job, and
# it names the functions the 1,017 recovered lines do not cover.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"

OBJ=/work/out/fh1-slim-extdata/fh1_switch_main.o
if [ ! -f "$OBJ" ]; then echo "FATAL: no object at $OBJ"; exit 2; fi
ls -l "$OBJ"

echo ""
echo "=== total defined text symbols ==="
aarch64-none-elf-nm "$OBJ" | grep -cE ' [TtWwBbDdRr] '

echo ""
echo "=== defined symbols by size, largest 45 ==="
aarch64-none-elf-nm --size-sort -S "$OBJ" | grep -E ' [TtWw] ' | tail -45

echo ""
echo "=== every symbol matching fh1_ (the project's own functions) ==="
aarch64-none-elf-nm --size-sort -S "$OBJ" | grep -iE 'fh1_' | head -60

echo ""
echo "=== is there any DWARF in this object? ==="
aarch64-none-elf-readelf -S "$OBJ" | grep -iE 'debug|Name|\[' | head -20

echo ""
echo "=== does it define the three census symbols the guest TUs need? ==="
for s in fh1_pc_sample fh1_walk_probe 'fh1_watch'; do
  printf '  %-18s ' "$s"
  if aarch64-none-elf-nm "$OBJ" | grep -q "$s"; then echo "DEFINED"; else echo "absent (pre-dates the census work)"; fi
done
