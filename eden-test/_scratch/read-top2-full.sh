#!/bin/bash
# sub_824683B0 (213 entries) and sub_82CBB4D0 (210) are 46% of the guest's entire
# execution.  Read them properly this time: full body, imports, callers, and any back
# edge.  Previous attempts on these two were announced before being verified.
set -u
GEN=/work/.local/pinyon-shift/.local/generated/default
OUT=/work/eden-test/_scratch/top2
mkdir -p "$OUT"

for fn in sub_824683B0 sub_82CBB4D0; do
  hit=$(grep -l "DEFINE_REX_FUNC($fn)" "$GEN"/pinyon_shift_recomp.*.cpp 2>/dev/null | head -1)
  [ -z "$hit" ] && { echo "$fn NOT FOUND"; continue; }
  ln=$(grep -n "DEFINE_REX_FUNC($fn)" "$hit" | head -1 | cut -d: -f1)
  echo "############ $fn  $(basename "$hit"):$ln ############"
  # Extract up to the NEXT DEFINE_REX_FUNC so the body is complete
  end=$(awk -v s="$ln" 'NR>s && /DEFINE_REX_FUNC\(/ {print NR; exit}' "$hit")
  [ -z "$end" ] && end=$((ln+300))
  echo "  body lines: $((end-ln))"
  sed -n "$((ln+1)),$((end-1))p" "$hit" > "$OUT/$fn.ppc"
  echo "  --- imports ---"
  grep -oE '__imp__[A-Za-z0-9_]+' "$OUT/$fn.ppc" | sort | uniq -c | sed 's/^/    /'
  echo "  --- called guest functions ---"
  grep -oE '\bsub_[0-9A-F]{8}\b' "$OUT/$fn.ppc" | sort | uniq -c | sort -rn | head -10 | sed 's/^/    /'
  echo "  --- branch targets that go BACKWARD (a back edge = a possible spin) ---"
  # every label and every branch target in the body
  labels=$(grep -oE '^\s*loc_[0-9A-F]+:' "$OUT/$fn.ppc" | tr -d ' :' | sed 's/loc_//' | sort -u)
  for t in $(grep -oE 'b[a-z]* +0x[0-9a-f]+' "$OUT/$fn.ppc" | grep -oE '0x[0-9a-f]+' | sed 's/0x//' | sort -u); do
    for l in $labels; do
      # target address numerically less than the label's address => backward
      if [ $((16#$t)) -lt $((16#$l)) ]; then echo "    back edge: branch to 0x$t  <- label loc_$l"; fi
    done
  done | sort -u | head -8
  echo "  --- constant globals materialised (lis) ---"
  grep -oE '// lis r[0-9]+,-[0-9]+' "$OUT/$fn.ppc" | sort -u | head -6 | sed 's/^/    /'
  echo ""
done
echo "full bodies saved to $OUT/*.ppc"
