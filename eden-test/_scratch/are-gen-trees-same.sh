#!/bin/bash
# The rebuild scripts use GEN=/work/gen.  link-trace.sh uses
# GEN=/work/.local/pinyon-shift/.local/generated.  Same tree or not?
# If they are not the same, rebuilding through full-rebuild.sh changes nothing.
set -u
echo "=== do both paths exist, and are they the same inode? ==="
for p in /work/gen /work/.local/pinyon-shift/.local/generated; do
  if [ -e "$p" ]; then
    echo "  EXISTS  $p"
    echo "          realpath: $(readlink -f "$p")"
    echo "          dev:inode: $(stat -c '%d:%i' "$p")"
  else
    echo "  MISSING $p"
  fi
done
echo ""
echo "=== is /work/gen a symlink into the real tree, or the reverse? ==="
ls -ld /work/gen /work/.local/pinyon-shift/.local/generated 2>&1 | sed 's/^/  /'
echo ""
echo "=== object counts under each ==="
echo "  /work/gen/obj-aarch64                : $(ls -1 /work/gen/obj-aarch64/*.o 2>/dev/null | wc -l)"
echo "  .../.local/pinyon-shift/.local/gen   : $(ls -1 /work/.local/pinyon-shift/.local/generated/obj-aarch64/*.o 2>/dev/null | wc -l)"
echo "  /work/gen/default recomp cpp         : $(ls -1 /work/gen/default/pinyon_shift_recomp.*.cpp 2>/dev/null | wc -l)"
echo "  .../pinyon-shift/.local/generated    : $(ls -1 /work/.local/pinyon-shift/.local/generated/default/pinyon_shift_recomp.*.cpp 2>/dev/null | wc -l)"
echo ""
echo "=== NEWEST object under each, with its date ==="
for p in /work/gen /work/.local/pinyon-shift/.local/generated; do
  n=$(ls -t "$p"/obj-aarch64/*.o 2>/dev/null | head -1)
  echo "  $p -> ${n:-none}"
  [ -n "$n" ] && echo "        mtime: $(stat -c %y "$n")"
done
echo ""
echo "=== the TU count build-all-aarch64.sh plans to compile ==="
grep -nE 'COUNT=' /work/.local/pinyon-shift/.local/generated/build-all-aarch64.sh | head -3 | sed 's/^/  /'
echo ""
echo "=== does build-all-aarch64.sh compile the recomp TUs into obj-aarch64? ==="
grep -nE 'obj-aarch64|pinyon_shift_recomp' /work/.local/pinyon-shift/.local/generated/build-all-aarch64.sh | head -8 | sed 's/^/  /'
