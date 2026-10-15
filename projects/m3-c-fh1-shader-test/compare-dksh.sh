#!/usr/bin/env bash
# Did UAM actually change anything when we added `in vec4 inPosition`?
# If the two .dksh files are byte-identical, UAM ignored the new input and
# the whole "missing in declaration" theory needs a different fix.
set -uo pipefail
A=/work/build/fix5/vs.dksh                 # original (from the M3-C batch)
B=/work/build/fix13/fh1_vs_fixed.dksh      # patched with inPosition
echo "=== sizes ==="
ls -la $A $B
echo ""
echo "=== md5 ==="
md5sum $A $B
echo ""
echo "=== byte diff count ==="
if cmp -l $A $B > /tmp/d.txt 2>/dev/null; then
  echo "  IDENTICAL — UAM produced the same binary; inPosition was dropped"
else
  n=$(wc -l < /tmp/d.txt)
  echo "  $n bytes differ"
  echo "  first 20 diffs (offset  old  new):"
  head -20 /tmp/d.txt
fi
echo ""
echo "=== control section (first 0x100 bytes) of each ==="
echo "--- original ---"
od -A x -t x1 -N 256 $A | head -18
echo "--- patched ---"
od -A x -t x1 -N 256 $B | head -18
echo ""
echo "=== re-dump the patched GLSL the way UAM sees it ==="
grep -nE 'layout|^\}|^void main|gl_Position' /work/build/fix13/fh1_vs_fixed.glsl | head -20
echo ""
echo "=== does the hand-written tri_vsh declare any in? (it renders fine) ==="
grep -nE 'layout|^\}|^void main|gl_Position' /work/build/fix3/tri_vsh.glsl 2>/dev/null | head -10
