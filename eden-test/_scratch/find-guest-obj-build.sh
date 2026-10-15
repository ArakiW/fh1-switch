#!/bin/bash
# Where does obj-aarch64/ come from, and what rebuilds it?  Without this, nothing
# edited in pinyon_shift_pch.h can ever reach the running binary.
set -u
GEN=/work/.local/pinyon-shift/.local/generated
echo "=== obj-aarch64: how many objects, and when ==="
ls -1 "$GEN/obj-aarch64"/*.o 2>/dev/null | wc -l | sed 's/^/  .o count: /'
ls -l --time-style=full-iso "$GEN/obj-aarch64" 2>/dev/null | head -4
echo ""
echo "  newest .o : $(ls -t "$GEN/obj-aarch64"/*.o 2>/dev/null | head -1)"
echo "  PCH mtime : $(stat -c %y "$GEN/default/pinyon_shift_pch.h" 2>/dev/null)"
echo ""
echo "=== does any object in that tree reference fh1_watch / fh1_pc_sample? ==="
export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"
hits=0
for o in "$GEN/obj-aarch64"/pinyon_shift_recomp.72.o \
         "$GEN/obj-aarch64"/pinyon_shift_recomp.30.o \
         "$GEN/obj-aarch64"/pinyon_shift_recomp.37.o; do
  [ -f "$o" ] || continue
  n=$(aarch64-none-elf-nm -C "$o" 2>/dev/null | grep -c 'fh1_watch\|fh1_pc_sample')
  echo "  $(basename "$o") : $n"
  hits=$((hits+n))
done
echo "  total hook references: $hits"
echo "  POSITIVE CONTROL (must be > 0 or nm is broken here):"
aarch64-none-elf-nm -C "$GEN/obj-aarch64/pinyon_shift_recomp.72.o" 2>/dev/null | grep -c 'sub_' | sed 's/^/    sub_* symbols: /'
echo ""
echo "=== which scripts mention obj-aarch64 ? ==="
grep -rln 'obj-aarch64' /work --include=*.sh 2>/dev/null | head -10
echo ""
echo "=== is there a compile command for the guest TUs anywhere? ==="
grep -rn 'obj-aarch64' /work/.local/pinyon-shift/.local/generated/ladder/*.sh 2>/dev/null | head -10
