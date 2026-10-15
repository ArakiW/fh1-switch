#!/bin/bash
# Pick the right script to rebuild obj-aarch64/ and know what it will cost.
# Prints headers and the object counts each script claims to build; asserts nothing.
set -u
G=/work/.local/pinyon-shift/.local/generated
for f in build-all-aarch64.sh full-rebuild-v2.sh full-rebuild.sh; do
  echo "################ $f ################"
  p="$G/$f"
  if [ ! -f "$p" ]; then echo "  MISSING"; echo; continue; fi
  echo "  lines: $(wc -l < "$p")   mtime: $(stat -c %y "$p")"
  echo "  --- first 22 lines ---"
  head -22 "$p" | sed 's/^/    /'
  echo "  --- does it compile obj-aarch64/*.o ? ---"
  grep -nE 'obj-aarch64|-o .*\.o' "$p" | head -6 | sed 's/^/    /'
  echo
done
echo "=== how big is the job? ==="
echo "  guest recomp .cpp: $(ls -1 $G/default/pinyon_shift_recomp.*.cpp 2>/dev/null | wc -l)"
echo "  current .o       : $(ls -1 $G/obj-aarch64/*.o 2>/dev/null | wc -l)"
echo ""
echo "=== the codegen outputs the rebuild would need (are they present?) ==="
for x in pinyon_shift_register.cpp pinyon_shift_init.cpp pinyon_shift_funcs.h \
         pinyon_shift_pch.h kHostTable.cpp; do
  [ -f "$G/default/$x" ] && echo "  OK      $x" || echo "  MISSING $x"
done
echo ""
echo "=== does the rebuild need a codegen step first? ==="
grep -rn 'register.cpp\|codegen' "$G/build-all-aarch64.sh" 2>/dev/null | head -5 | sed 's/^/    /'
