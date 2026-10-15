#!/bin/bash
# Locate the drainer and the three near-busy writers, and dump how each materialises
# its address.  Prints raw values only.
set -u
GEN=/work/.local/pinyon-shift/.local/generated/default
for fn in sub_82A746F8 sub_82A75328 sub_82A77648 sub_82A74660 sub_82A73840; do
  hit=$(grep -ln "DEFINE_REX_FUNC($fn)" "$GEN"/pinyon_shift_recomp.*.cpp 2>/dev/null | head -1)
  if [ -z "$hit" ]; then echo "=== $fn : NOT FOUND ==="; continue; fi
  line=$(grep -n "DEFINE_REX_FUNC($fn)" "$hit" | head -1 | cut -d: -f1)
  echo "=== $fn  ->  $(basename "$hit"):$line ==="
  # every address materialisation, with the instruction that produced it
  sed -n "${line},$((line+400))p" "$hit" \
    | grep -nE 'lis r[0-9]+,|addi r[0-9]+,r[0-9]+,|ctx\.r[0-9]+\.s64 = -?[0-9]+;' \
    | head -14 | sed 's/^/    /'
  echo ""
done
