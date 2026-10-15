#!/bin/bash
# sub_82CBB4D0 stamps 0xFFFF at [r31+28] and [r31+32].  If its r31 were the job-queue
# global 0x83316590, then [r31+32] == 0x833165B0 == the busy flag, and the heartbeat
# probe -- which reads 0x833165B0 every single beat -- could not possibly read 0.
# So either r31 is something else, or the store is undone.  Settle it by reading how
# r31 is established in this function and who calls it with what.
set -u
GEN=/work/.local/pinyon-shift/.local/generated/default
f=$GEN/pinyon_shift_recomp.19.cpp
ln=$(grep -n 'DEFINE_REX_FUNC(sub_82CBB4D0)' "$f" | cut -d: -f1)
echo "=== sub_82CBB4D0 at recomp.19.cpp:$ln : how r31 is set ==="
sed -n "$((ln+1)),$((ln+60))p" "$f" | grep -E '^\s*// ' | head -30 | sed 's/^/  /'
echo ""
echo "=== does it EVER materialise 0x83316590 or anything in 0x8331xxxx? ==="
sed -n "$((ln+1)),$((ln+200))p" "$f" | grep -E '// (lis|addi|ori) ' | grep -E '\-319[0-9][0-9]|\-320[0-9][0-9]' | head -5 | sed 's/^/  /'
echo "  (empty = no 0x8331xxxx constant in this function body)"
echo ""
echo "=== direct callers of sub_82CBB4D0, with the register they pass as r3 ==="
grep -n 'sub_82CBB4D0(ctx, base)' "$GEN"/pinyon_shift_recomp.*.cpp 2>/dev/null | head -8 | while IFS=: read -r file line; do
  fn=$(head -n "$line" "$file" | grep -n 'DEFINE_REX_FUNC(' | tail -1 | sed 's/.*DEFINE_REX_FUNC(\([A-Za-z_0-9]*\)).*/\1/')
  echo "  $(basename "$file"):$line  in ${fn:-?}"
  s=$((line-6)); [ "$s" -lt 1 ] && s=1
  sed -n "${s},${line}p" "$file" | grep -E '^\s*// (mr|mr\.|li|addi) ' | tail -3 | sed 's/^/      /'
done
