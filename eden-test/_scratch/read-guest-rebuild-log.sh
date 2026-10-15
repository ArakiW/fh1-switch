#!/bin/bash
set -u
G=/work/.local/pinyon-shift/.local/generated
echo "=== build-all-aarch64.log : last 30 lines ==="
tail -30 "$G/build-all-aarch64.log" 2>/dev/null | sed 's/^/  /'
echo ""
echo "=== tsv present? ==="
ls -l "$G/build-all-aarch64.tsv" 2>&1 | sed 's/^/  /'
echo ""
echo "=== tsv ok/fail tally ==="
if [ -f "$G/build-all-aarch64.tsv" ]; then
  cut -f2 "$G/build-all-aarch64.tsv" | sort | uniq -c | sed 's/^/  /'
  echo "  --- first failures ---"
  grep -P '\tfail\t' "$G/build-all-aarch64.tsv" | head -6 | sed 's/^/    /'
fi
echo ""
echo "=== any .err files with content ==="
n=0
for f in "$G"/obj-aarch64/*.err; do
  [ -s "$f" ] || continue
  n=$((n+1)); [ "$n" -le 3 ] && { echo "  --- $(basename "$f") ---"; head -6 "$f" | sed 's/^/      /'; }
done
echo "  non-empty .err count: $n"
