#!/bin/bash
# recover-main-o-facts.sh -- read-only fact extraction from the ORIGINAL compiled
# object of the destroyed TU.
#
# WHY THIS FILE EXISTS
# --------------------
# projects/nro-slimming/src/fh1_switch_main_extdata.cpp was truncated to 0 bytes
# by an ENOSPC edit. 1,017 of 1,821 lines were recovered as text. The other 804
# lines were never read by any tool and exist nowhere as text.
#
# out/fh1-trace/main.o (563,656 B, 2026-10-04 17:02) is the COMPILED object of
# that same file, and out/fh1-trace/fh1-switch.elf is the NRO it linked into.
# An object file is not the source: it cannot give back a comment, a line break
# or a variable name. What it CAN give back, exactly and without guessing, is
#
#   * the complete set of symbols the TU defined  -> which functions existed
#   * the complete set of symbols it referenced   -> what it needed from other TUs
#   * every string literal in .rodata             -> the exact report formats and
#                                                    the exact file paths
#
# That is the difference between reimplementing from a guess and reimplementing
# from a measured inventory. It is still a reimplementation: the recovered text
# ranges stay byte-for-byte, and every gap line written back is new code.
#
# THIS SCRIPT MODIFIES NOTHING. It only reads, and it only writes to /tmp.
#
# Run INSIDE the container as a file, never as an inline `docker run -lc`:
# PowerShell rewrites quotes, $(...) and < on such a command line.
#
#   docker run --rm -v "E:\AI\FH1_SWITCH:/work" ac-switch-builder-llvm18:latest \
#     bash /work/eden-test/_scratch/recover-main-o-facts.sh
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH

OBJ=/work/out/fh1-trace/main.o
OUT=/tmp/main-o-facts
rm -rf "$OUT"
mkdir -p "$OUT"

if [ ! -f "$OBJ" ]; then
  echo "FATAL: $OBJ not found"
  exit 9
fi

echo "########## 0. the object ##########"
ls -l "$OBJ"
aarch64-none-elf-size "$OBJ"
echo ""
echo "-- sections --"
aarch64-none-elf-objdump -h "$OBJ" | sed -n '4,60p'

echo ""
echo "########## 1. GLOBAL symbols this TU DEFINES (the original's own functions) ##########"
aarch64-none-elf-nm -C --defined-only --extern-only "$OBJ" 2>/dev/null | sort -k3 > "$OUT/defined.txt"
wc -l < "$OUT/defined.txt" | sed 's/^/  count: /'
cat "$OUT/defined.txt"

echo ""
echo "########## 2. STATIC/local symbols (file-scope helpers) ##########"
aarch64-none-elf-nm -C --defined-only "$OBJ" 2>/dev/null \
  | awk 'NF>=3 && $(NF-2) ~ /^[a-z]$/ {print}' | sort -k3 > "$OUT/local.txt"
wc -l < "$OUT/local.txt" | sed 's/^/  count: /'
cat "$OUT/local.txt"

echo ""
echo "########## 3. symbols this TU NEEDS from other TUs (undefined) ##########"
aarch64-none-elf-nm -C -u "$OBJ" 2>/dev/null | sort -k2 > "$OUT/undef.txt"
wc -l < "$OUT/undef.txt" | sed 's/^/  count: /'
# The guest sub_*/__imp__* imports are thousands of lines of noise; the ones that
# matter for the reimplementation are the project + SDK names.
grep -vE ' (sub_|__imp__sub_|__save|__rest|__imp____)' "$OUT/undef.txt" | sed 's/^/  /'

echo ""
echo "########## 4. every string literal in the object ##########"
# strings(1) over the whole file would also hit code bytes that happen to look
# printable. .rodata only, so this is the literal pool and nothing else.
aarch64-none-elf-objdump -s -j .rodata "$OBJ" > "$OUT/rodata.txt" 2>/dev/null
echo "  .rodata dump: $(stat -c%s "$OUT/rodata.txt") B"
strings -n 4 "$OBJ" | sort -u > "$OUT/strings_all.txt"
wc -l < "$OUT/strings_all.txt" | sed 's/^/  all strings: /'

echo ""
echo "-- strings that look like our own report formats / paths / messages --"
grep -aE '^[A-Za-z0-9_ .:/%<>@=+*\[\]-]{6,}$' "$OUT/strings_all.txt" \
  | grep -aE '%|sdmc:|fh1|FH1|LOAD|Setup|Setup|BOOTGATE|JOB-QUEUE|WAITER|HANDLE|GAP|HOSTPTR|STUCK|THREADS|IMPORT|STACK|NULL HOST|PC-SAMPLE|CALL-CENSUS|WALK|xmedia|speech|facade|default\.xex|kernel_init|Install|Register' \
  | sed 's/^/  /'

echo ""
echo "########## 5. text size per function (which helpers were big enough to care) ##########"
aarch64-none-elf-nm -C -S --defined-only "$OBJ" 2>/dev/null | awk 'NF>=4' | sort -k2 > "$OUT/sizes.txt"
wc -l < "$OUT/sizes.txt" | sed 's/^/  count: /'
echo "  -- largest 40 by .text size --"
sort -k2 -r "$OUT/sizes.txt" | head -40 | sed 's/^/  /'

echo ""
echo "DONE"
