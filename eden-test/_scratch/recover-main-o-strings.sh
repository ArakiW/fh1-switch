#!/bin/bash
# recover-main-o-strings.sh -- third pass: the literal pool and main()'s code.
#
# The symbol inventory (recover-main-o-detail.sh) gave the SHAPE of the destroyed
# file. This pass gives its two remaining hard facts:
#
#   1. Every string literal, at its file offset, in the order the compiler
#      emitted them. mark() / say() / tracef() arguments are literals, so this is
#      the boot script's own vocabulary, and the report formats come out of it
#      byte-exact instead of from a guess.
#   2. main()'s relocation stream. Each call site names the function it calls
#      and the .rodata offset of the literal it passes, which orders the boot
#      sequence. That is what pins down gap 1496-1699.
#
# READ-ONLY. Writes only to /tmp.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH

OBJ=/work/out/fh1-trace/main.o
OUT=/tmp/main-o-strings
rm -rf "$OUT"; mkdir -p "$OUT"

echo "########## 1. rodata sections present ##########"
aarch64-none-elf-objdump -h "$OBJ" | grep -E 'rodata|\.data|\.bss' | sed 's/^/  /'

echo ""
echo "########## 2. every literal >= 3 chars, with file offset (emission order) ##########"
# -t d gives a decimal offset, and -n 3 keeps the short ones that matter here
# (the two-character SDK log prefixes and the two-letter facade tags).
strings -t d -n 3 "$OBJ" \
  | grep -vE '^\s*[0-9]+ (sub_|__imp__|_ZN|_ZS|_ZT|_ZSAB|_ZZ)' \
  | grep -avE '^\s*[0-9]+ [A-Za-z0-9_]{1,3}$' \
  | awk '{ off=$1; $1=""; sub(/^ +/,""); printf "  %10s  %s\n", off, $0 }' \
  | grep -aE 'fh1|FH1|sdmc|xmedia|speech|facade|default|Setup|setup|Load|load|kernel|Kernel|boot|BOOT|FAIL|fail|ok|OK|mark|alive|THREAD|IMPORT|STUCK|STACK|WAIT|QUEUE|GATE|PC-|CALL-|WALK|HOSTPTR|HANDLE|GAP|NULL|CRASH|TRACE|rex|xex|XEX|blob|table|dispatch|graphics|audio|gpu|deko|install|Install|Runtime|runtime|version|magic|%' \
  | head -250

echo ""
echo "########## 3. main(): call sites in order, with their string arguments ##########"
# .rodata is emitted before .text, so an adrp/add pair naming offset X means the
# literal at X. Pull both the relocations and the adrp/add pairs in address
# order; that is the boot script, in the order it runs.
aarch64-none-elf-objdump -dr -C --section=.text "$OBJ" \
  | awk '/<main>:/{f=1} f&&/^$/{exit} f' > "$OUT/main.asm"
wc -l < "$OUT/main.asm" | sed 's/^/  main asm lines: /'
grep -E 'R_AARCH64_CALL|R_AARCH64_JUMP|R_AARCH64_ADR' "$OUT/main.asm" \
  | sed 's/^ *//' | sed 's/^/  /' | head -300

echo ""
echo "########## 4. LoadAndUnpack: the blob validation, as code ##########"
aarch64-none-elf-objdump -dr -C --section=.text "$OBJ" \
  | awk '/LoadAndUnpack/{f=1} f&&/^$/{exit} f' | head -160 | sed 's/^/  /'

echo ""
echo "########## 5. LoadFacade: the facade table load, as code ##########"
aarch64-none-elf-objdump -dr -C --section=.text "$OBJ" \
  | awk '/LoadFacade/{f=1} f&&/^$/{exit} f' | head -120 | sed 's/^/  /'

echo ""
echo "DONE"
