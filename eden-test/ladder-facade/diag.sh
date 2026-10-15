#!/bin/bash
# diag.sh -- read-only investigation of three things build-facades.sh flagged:
#   1. the real per-entry size of the blob (my verifier assumed 12 B)
#   2. whether `sub_88050000` is DEFINED or only `__imp__sub_88050000` is
#   3. what the 922 cross-module collisions actually are
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
OUT=/work/out/fh1-facade
STAGE=/work/projects/nro-slimming/stage

echo "=== 1. blob per-entry size, cross-checked against the MAIN title's blob ==="
for b in "$STAGE/ppc_func_mappings.bin" "$STAGE/ppc_func_mappings_xmedia.bin" \
         "$STAGE/ppc_func_mappings_speech.bin"; do
  [ -f "$b" ] || { echo "  MISSING $b"; continue; }
  sz=$(stat -c%s "$b")
  n=$(python3 -c 'import struct,sys;print(struct.unpack_from("<I",open(sys.argv[1],"rb").read(12),8)[0])' "$b")
  rem=$(( (sz - 16) ))
  echo "  $(basename "$b"): $(stat -c%s "$b") B, entry_count=$n, payload=$rem, payload/count = $(( rem / n )) B, count*8=$(( n*8 )), count*12=$(( n*12 ))"
done
echo "  C++ Entry struct: struct Entry { uint32_t guest; uint32_t ordinal; } => 8 B, no padding"

echo ""
echo "=== 2. is sub_88050000 a DEFINED symbol? ==="
echo "--- facade recomp.0.o, all symbols matching sub_88050000 ---"
aarch64-none-elf-nm "$OUT/obj-xmedia/pinyon_shift_recomp.0.o" 2>/dev/null | grep 'sub_88050000'
echo "--- main title obj-aarch64/pinyon_shift_recomp.0.o, same ---"
aarch64-none-elf-nm /work/.local/pinyon-shift/.local/generated/obj-aarch64/pinyon_shift_recomp.0.o 2>/dev/null | grep 'sub_823E' | head -4
echo "--- kHostTable_xmedia.o: is its sub_88050000 ref UNDEFINED? ---"
aarch64-none-elf-nm "$OUT/kHostTable_xmedia.o" 2>/dev/null | grep -E 'sub_88050000'
echo "--- ld -r result: defined (upper case) vs undefined (U) for sub_88050000 ---"
aarch64-none-elf-nm "$OUT/linked-xmedia.o" 2>/dev/null | grep -E 'sub_88050000' | head -5
echo "--- counts in linked-xmedia.o ---"
printf '  defined sub_*  (exact name match) : %s\n' "$(aarch64-none-elf-nm --defined-only "$OUT/linked-xmedia.o" 2>/dev/null | awk 'NF==3 && $3 ~ /^sub_[0-9A-F]+$/ {print}' | wc -l)"
printf '  defined __imp__sub_*             : %s\n' "$(aarch64-none-elf-nm --defined-only "$OUT/linked-xmedia.o" 2>/dev/null | awk 'NF==3 && $3 ~ /^__imp__sub_[0-9A-F]+$/ {print}' | wc -l)"
printf '  UNDEFINED sub_* (exact)          : %s\n' "$(aarch64-none-elf-nm "$OUT/linked-xmedia.o" 2>/dev/null | awk '$1=="U" && $2 ~ /^sub_[0-9A-F]+$/ {print}' | wc -l)"
printf '  archive members pulled in        : %s of 39\n' "$(aarch64-none-elf-ar t "$OUT/librex-facade-xmedia.a" | wc -l)"

echo ""
echo "=== 3. the 922 cross-module collisions, categorised ==="
sed -e 's/__imp____restfpr_[0-9]*/__imp____restfpr_*/' \
    -e 's/__imp____restgpr_[0-9]*/__imp____restgpr_*/' \
    -e 's/__imp____savevmx_[0-9]*/__imp____savevmx_*/' \
    -e 's/__imp____savegpr_[0-9]*/__imp____savegpr_*/' \
    -e 's/__imp____restvmx_[0-9]*/__imp____restvmx_*/' \
    -e 's/__imp____restdwords_[0-9]*/__imp____restdwords_*/' \
    -e 's/__imp____save32gpr_[0-9]*/__imp____save32gpr_*/' \
    -e 's/__imp____rest32gpr_[0-9]*/__imp____rest32gpr_*/' \
    -e 's/__imp__sub_[0-9A-F]*/__imp__sub_*/' \
    "$OUT/collisions.txt" | sort | uniq -c | sort -rn
echo ""
echo "--- are any of them guest-address-encoded (i.e. real sub_*)? ---"
grep -cE '^(sub_|__imp__sub_)' "$OUT/collisions.txt" || true
echo "--- symbol BINDING of a colliding symbol in each module (lower=local, W=weak, T/D=strong) ---"
for s in __imp____restfpr_14 DW.ref.__gxx_personality_v0; do
  printf '  %-32s xmedia: %s\n' "$s" "$(aarch64-none-elf-nm --defined-only "$OUT/obj-xmedia"/*.o 2>/dev/null | grep -m1 " $s\$" | cut -c1-60)"
  printf '  %-32s speech: %s\n' "$s" "$(aarch64-none-elf-nm --defined-only "$OUT/obj-speech"/*.o 2>/dev/null | grep -m1 " $s\$" | cut -c1-60)"
done
echo "DONE"
