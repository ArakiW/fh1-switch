#!/bin/bash
# Two agents disagreed about the rlwinm codegen.  One says compute_mask(MB+32,ME+32)
# is correct; the other says `rlwinm r11,r29,0,17,18` compiled to &0x6000 instead of
# &0x60000.  A contradiction between two instruments is a signal, so settle it here
# by reading the emitter and by compiling one instruction both ways.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$PATH"
SDK=/work/.local/pinyon-shift/.local/rexglue

echo "=== the generated line, verbatim ==="
grep -n -A1 'rlwinm r11,r29,0,17,18' \
  /work/.local/pinyon-shift/.local/generated/default/pinyon_shift_recomp.169.cpp | head -6 | sed 's/^/  /'
echo ""
echo "=== the emitter: how is the mask computed? ==="
f=$(grep -rl 'build_rlwinm' "$SDK/src" 2>/dev/null | head -1)
echo "  file: ${f:-NOT FOUND}"
[ -n "$f" ] && grep -n -A14 'bool BuilderContext::build_rlwinm\|build_rlwinm(' "$f" | head -30 | sed 's/^/  /'
echo ""
echo "=== compute_mask definition ==="
grep -rn -A14 'compute_mask' "$SDK/include/rex/codegen/"*.h "$SDK/src/codegen/"*.cpp 2>/dev/null | head -26 | sed 's/^/  /'
