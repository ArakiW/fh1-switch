#!/bin/bash
# The build reported 234 ok / 270M / 13 min, but obj-aarch64/ still holds 28-Sep
# recomp objects.  Find where the output actually went.
set -u
G=/work/.local/pinyon-shift/.local/generated
echo "=== every .o modified today, anywhere under /work ==="
find /work -name '*.o' -newermt '2026-10-04' 2>/dev/null | head -10 | sed 's/^/  /'
echo "  count: $(find /work -name '*.o' -newermt '2026-10-04' 2>/dev/null | wc -l)"
echo ""
echo "=== dir sizes / mtimes for the candidate outputs ==="
for d in "$G/obj-aarch64" "$G/default/obj-aarch64" /work/gen/obj-aarch64; do
  if [ -d "$d" ]; then
    echo "  $d"
    echo "     .o count: $(ls -1 "$d"/*.o 2>/dev/null | wc -l)"
    echo "     newest  : $(ls -t "$d"/*.o 2>/dev/null | head -1 | xargs -r stat -c '%y %n' 2>/dev/null)"
    echo "     size    : $(du -sh "$d" 2>/dev/null | cut -f1)"
  else
    echo "  $d  MISSING"
  fi
done
echo ""
echo "=== what the log says the output path was ==="
grep -nE 'obj-aarch64|OBJ=' "$G/build-all-aarch64.sh" | head -8 | sed 's/^/  /'
echo ""
echo "=== sample lines from the tsv (do the paths look right?) ==="
head -3 "$G/build-all-aarch64.tsv" | sed 's/^/  /'
echo ""
echo "=== where does the script cd to before compiling? ==="
grep -nE '^\s*cd |cd "\$' "$G/build-all-aarch64.sh" | head -6 | sed 's/^/  /'
echo ""
echo "=== is the tsv reporting objects that exist NOW? ==="
miss=0; tot=0
while IFS=$'\t' read -r u st d; do
  tot=$((tot+1))
  [ -f "$G/obj-aarch64/${u%.cpp}.o" ] || miss=$((miss+1))
done < "$G/build-all-aarch64.tsv"
echo "  units in tsv: $tot   objects missing on disk: $miss"
