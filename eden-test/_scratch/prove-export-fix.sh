#!/bin/bash
# Prove the export fix, cheaply, on three units only -- and prove the objects land in
# obj-aarch64/ this time, by content, because mtime on this bind mount is not reliable.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$PATH"
G=/work/.local/pinyon-shift/.local/generated
S=$G/build-all-aarch64.sh
OBJ=$G/obj-aarch64

echo "=== syntax ==="
bash -n "$S" && echo "  SYNTAX OK" || exit 1
echo ""
echo "=== 3 units through the script's own xargs path, then check WHERE they landed ==="
cd "$G/default" || exit 1
rm -f "$OBJ/pinyon_shift_recomp.9.o" /pinyon_shift_recomp.9.o
bash -c 'source /dev/stdin <<< "$(sed -n "1,88p" '"$S"')"; echo "$UNITS" | head -3 | xargs -P 2 -I{} bash -c "compile_one \"\$@\"" _ {}' 2>&1 | sed 's/^/  /'
echo ""
echo "  in obj-aarch64 : $([ -f "$OBJ/pinyon_shift_recomp.9.o" ] && echo YES || echo NO)"
echo "  at filesystem root : $([ -f /pinyon_shift_recomp.9.o ] && echo 'YES - STILL BROKEN' || echo no)"
echo ""
echo "=== and the object that landed must reference the hooks (content) ==="
for f in 9; do
  c=$(aarch64-none-elf-nm -C "$OBJ/pinyon_shift_recomp.$f.o" 2>/dev/null | grep -c 'fh1_watch::Count')
  p=$(aarch64-none-elf-nm -C "$OBJ/pinyon_shift_recomp.$f.o" 2>/dev/null | grep -c 'fh1_pc_sample')
  s=$(aarch64-none-elf-nm -C "$OBJ/pinyon_shift_recomp.$f.o" 2>/dev/null | grep -c 'sub_')
  echo "  recomp.$f.o : Count=$c pc_sample=$p  (positive control: $s sub_* symbols)"
  [ "$c" -gt 0 ] && [ "$p" -gt 0 ] || { echo "  FAIL: hooks not referenced"; exit 1; }
done
echo ""
echo "EXPORT FIX VERIFIED: output lands in obj-aarch64/ and carries both hooks."
