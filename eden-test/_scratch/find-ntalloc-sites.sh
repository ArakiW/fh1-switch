#!/bin/bash
set -u
GEN=/work/.local/pinyon-shift/.local/generated/default
for f in "$GEN"/pinyon_shift_recomp.*.cpp; do
  n=$(grep -c '__imp__NtAllocateVirtualMemory' "$f" 2>/dev/null)
  [ "$n" = "0" ] && continue
  echo "--- $(basename "$f") : $n site(s) ---"
  grep -n '__imp__NtAllocateVirtualMemory' "$f" | cut -d: -f1 | while read -r ln; do
    fn=$(head -n "$ln" "$f" | grep -n 'DEFINE_REX_FUNC(' | tail -1 | sed 's/.*DEFINE_REX_FUNC(\([A-Za-z_0-9]*\)).*/\1/')
    printf '  line %-7s in %s\n' "$ln" "${fn:-UNKNOWN}"
    start=$((ln-12)); [ "$start" -lt 1 ] && start=1
    sed -n "${start},${ln}p" "$f" | grep -E '^\s*// ' | tail -8 | sed 's/^/      /'
  done
done
echo ""
echo "=== sanity: the import really is referenced this many times ==="
grep -c '__imp__NtAllocateVirtualMemory' "$GEN"/pinyon_shift_recomp.*.cpp 2>/dev/null | grep -v ':0$' | sed 's/^/  /'
