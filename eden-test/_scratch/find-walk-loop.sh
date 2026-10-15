#!/bin/bash
# The anchor: sub_82F12558 walks 16-byte elements bounded only by
#   cmplw r27,r30 ; blt   (recomp.109.cpp around 33752)
# I need the loop head, the source of r30 and r27, and whether there is a sanity bound.
set -u
GEN=/work/.local/pinyon-shift/.local/generated/default
f=$GEN/pinyon_shift_recomp.109.cpp
ln=$(grep -n 'DEFINE_REX_FUNC(sub_82F12558)' "$f" | cut -d: -f1)
echo "=== sub_82F12558 at recomp.109.cpp:$ln ==="
[ -z "$ln" ] && { echo "not in 109; searching:"; grep -ln 'DEFINE_REX_FUNC(sub_82F12558)' "$GEN"/pinyon_shift_recomp.*.cpp; exit 1; }
sed -n "$((ln-4)),$((ln+3))p" "$f" | sed 's/^/  /'
echo ""
echo "=== the loop body around loc_82F12728 ==="
lb=$(grep -n 'loc_82F12728:' "$f" | head -1 | cut -d: -f1)
echo "  label at line $lb"
sed -n "$((lb-26)),$((lb+34))p" "$f" | grep -E '^\s*(loc_|//)' | sed 's/^/    /'
