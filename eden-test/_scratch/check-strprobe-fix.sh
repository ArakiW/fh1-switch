#!/bin/sh
# Single-TU syntax check for the fh1_str_probe pointer/value fix.
# The full build is many TUs / tens of minutes; this is seconds.
#
# Negative control first: a deliberately broken copy must FAIL.  Without that,
# rc=0 proves nothing -- that is exactly how the FH1_CALL_CENSUS gap hid a real
# compile error here.
set -u
SRC=/work/projects/nro-slimming/src/fh1_switch_main_extdata.cpp
OUT=/work/eden-test/_scratch

echo "########## NEGATIVE CONTROL ##########"
# Same directory as the real file, or quoted includes (fh1_trace.h) stop resolving and
# the control fails for the wrong reason -- which is worse than no control at all.
NCDIR=$(dirname "$SRC")
NC="$NCDIR/nc-strprobe-tmp.cpp"
sed 's/s.head_dword = \*p;/s.head_dword = *p/;' "$SRC" > "$NC"
if bash /work/eden-test/syntax-check-one.sh "$NC" >"$OUT/nc.log" 2>&1; then
  echo "NEGATIVE CONTROL FAILED: a broken file compiled cleanly."
  echo "  => the checker is not checking; do not trust the positive result below."
  rm -f "$NC"
  exit 20
fi
# The control only counts if it failed ON THIS FILE, not on a missing include: a
# broken control is worse than no control, because it passes for the wrong reason.
if ! grep -q 'nc-strprobe-tmp\.cpp.*error' "$OUT/nc.log"; then
  echo "NEGATIVE CONTROL INVALID: it failed for an unrelated reason:"
  grep -m3 'error' "$OUT/nc.log" | sed 's/^/  /'
  rm -f "$NC"
  exit 21
fi
echo "negative control correctly FAILED on the edited line:"
grep -m2 'error' "$OUT/nc.log" | sed 's/^/  /'
rm -f "$NC"

echo
echo "########## POSITIVE: real file ##########"
bash /work/eden-test/syntax-check-one.sh "$SRC"
rc=$?
echo "REAL FILE rc=$rc"
exit $rc
