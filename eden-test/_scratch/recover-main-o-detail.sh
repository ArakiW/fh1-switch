#!/bin/bash
# recover-main-o-detail.sh -- second, tighter pass over the ORIGINAL main.o.
#
# Companion to recover-main-o-facts.sh. That one proved the shape; this one
# strips the spdlog/fmt/fh1_trace template noise (hundreds of weak symbols from
# headers, none of them ours) and leaves only what the reimplementation needs:
#
#   1. every symbol DEFINED by this TU, local ones included. The anonymous
#      namespace that wraps LoadAndUnpack / trace / say / mark / dump_* shows up
#      as lowercase 't', so a --defined-only --extern-only listing hides exactly
#      the functions the gaps have to contain.
#   2. every symbol this TU needs from ANOTHER TU, minus the ~76k guest
#      sub_*/__imp__* imports. That list is the contract with the four probe TUs
#      (waiter_search.o, handle_census.o, guest_gap.o, hostptr_scan.o) and with
#      the SDK.
#   3. the string literals, in the order the compiler emitted them.
#   4. main()'s own instruction stream, which orders the mark()/say()/tracef()
#      calls and so pins down the boot sequence the gap has to reproduce.
#
# READ-ONLY. Writes only to /tmp.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH

OBJ=/work/out/fh1-trace/main.o
OUT=/tmp/main-o-detail
rm -rf "$OUT"; mkdir -p "$OUT"

echo "########## 1. every symbol this TU defines, project-owned only ##########"
# Drop the header template machinery: spdlog::, fmt::, fh1_trace:: (that one is
# a header we include, so its inline functions are legitimately emitted here,
# but they are not part of the destroyed file's own text).
aarch64-none-elf-nm -C -S --defined-only "$OBJ" 2>/dev/null \
  | grep -vE ' (spdlog|fmt|__gnu_cxx|std::)' \
  | grep -vE 'fh1_trace::|rex::log::|rex::diagnostics::' \
  | sort -k4 > "$OUT/defined.txt"
echo "  count: $(wc -l < "$OUT/defined.txt")"
# name + .text size + type, project symbols only
awk '{ t=$(NF-1); s=$(NF-2); n=$NF; for(i=1;i<NF-3;i++) n=n" "$i; printf "  %-6s %8s  %s\n", t, s, n }' "$OUT/defined.txt" | sort -k3

echo ""
echo "########## 2. symbols needed from OTHER TUs (guest sub_* noise removed) ##########"
aarch64-none-elf-nm -C -u "$OBJ" 2>/dev/null \
  | grep -vE ' (sub_[0-9A-Fa-f]|__imp__sub_[0-9A-Fa-f]|__imp____save|__save|__rest|__imp____rest)' \
  | grep -vE ' (spdlog|fmt)::' \
  | sort -k2 | sed 's/^/  /'

echo ""
echo "########## 3. string literals, in emission order (.rodata offset) ##########"
aarch64-none-elf-objdump -s -j .rodata.str1.1 "$OBJ" 2>/dev/null | head -5 | sed 's/^/  /'
aarch64-none-elf-objdump -s -j .rodata.str1.1 "$OBJ" 2>/dev/null \
  | awk '/^ [0-9a-f]+ /{ off=$1; $1=""; sub(/^ /,""); gsub(/  +/," "); print "  " off " " $0 }' \
  | head -200

echo ""
echo "########## 4. main(): the boot sequence, as relocations ##########"
aarch64-none-elf-objdump -dr -C --section=.text "$OBJ" 2>/dev/null \
  | awk '/<main>:/,/^$/' | grep -E 'R_AARCH64|call|<main>|adrp|bl\s' | head -400

echo ""
echo "########## 5. per-function .text size, project symbols, largest first ##########"
sort -k2 -r "$OUT/defined.txt" | awk '{ n=$NF; for(i=1;i<NF-2;i++) n=n" "$i; print "  " $(NF-2) "  " n }' | head -40

echo ""
echo "DONE"
