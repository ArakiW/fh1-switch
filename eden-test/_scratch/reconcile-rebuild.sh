#!/bin/bash
# Reconcile $REBUILD against what actually landed in $OUT.
# The link step builds its object list from $REBUILD via ${entry%%:*}, so a name in
# $REBUILD with no matching .o on disk is a guaranteed "cannot find" at link time.
# Reports raw values, asserts nothing.
set -u
OUT=/work/out/fh1-trace
S=/work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh

echo "=== \$REBUILD assignment line(s), with entries ==="
grep -n '^REBUILD=' "$S"
REBUILD=$(grep -m1 '^REBUILD=' "$S" | sed 's/^REBUILD=//')
n=0
missing=0
missing_list=""
for entry in $REBUILD; do
  name="${entry%%:*}"
  n=$((n+1))
  if [ ! -f "$OUT/$name.o" ]; then
    missing=$((missing+1))
    missing_list="$missing_list $name"
  fi
done
echo ""
echo "  \$REBUILD entries      : $n"
echo "  present as \$OUT/*.o  : $((n - missing))"
echo "  MISSING               : $missing"
if [ "$missing" -gt 0 ]; then
  echo "  missing names         :$missing_list"
fi
echo ""
echo "=== the first 6 entries verbatim (so the name:source shape is visible) ==="
i=0
for entry in $REBUILD; do
  i=$((i+1)); [ "$i" -gt 6 ] && break
  echo "  [$entry]  name='${entry%%:*}'  has_colon=$(case "$entry" in *:*) echo yes;; *) echo no;; esac)"
done
echo ""
echo "=== total .o in \$OUT ==="
ls -1 "$OUT"/*.o 2>/dev/null | wc -l
