#!/bin/bash
# The two functions that consume 46% of the guest's entire execution (213 + 210 of 917
# function entries), plus the third (sub_82CBB520, 35) already partially read.
# Names came from the PC sampler, which carries compile-time strings -- no resolution.
set -u
GEN=/work/.local/pinyon-shift/.local/generated/default
for fn in sub_824683B0 sub_82CBB4D0; do
  hit=$(grep -l "DEFINE_REX_FUNC($fn)" "$GEN"/pinyon_shift_recomp.*.cpp 2>/dev/null | head -1)
  if [ -z "$hit" ]; then echo "=== $fn : NOT FOUND ==="; continue; fi
  ln=$(grep -n "DEFINE_REX_FUNC($fn)" "$hit" | head -1 | cut -d: -f1)
  echo "############ $fn  ->  $(basename "$hit"):$ln ############"
  # Show the body: PPC comments + any import call + any back edge
  sed -n "$((ln+1)),$((ln+150))p" "$hit" \
    | grep -E '^\s*(loc_[A-Za-z0-9_]+:|// (b|bl|blr|cmp|cmpl|addi|ori|lis|lwz|stw|lbz|mtctr|bctrl|beq|bne|blt|bgt|bge|ble|rlwinm))' \
    | head -46 | sed 's/^/  /'
  echo ""
  echo "  --- import calls made by $fn ---"
  sed -n "$((ln+1)),$((ln+150))p" "$hit" | grep -oE '__imp__[A-Za-z0-9_]+' | sort | uniq -c | sed 's/^/    /'
  echo "  --- callee functions ---"
  sed -n "$((ln+1)),$((ln+150))p" "$hit" | grep -oE '\bsub_[0-9A-F]{8}\b' | sort | uniq -c | sort -rn | head -8 | sed 's/^/    /'
  echo ""
done
