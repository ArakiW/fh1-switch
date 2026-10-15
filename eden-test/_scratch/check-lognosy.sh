#!/bin/sh
# Single-TU syntax check for the log_noisy diagnostic change.
# NOTE: this script now passes -DFH1_CALL_CENSUS etc., so the code under test
# is actually compiled.  That gap is why an earlier revision of this probe
# "passed" and the real build failed 20 minutes later.
set -u
SRC=/work/projects/nro-slimming/src/fh1_switch_main_extdata.cpp
NCDIR=$(dirname "$SRC")

echo "########## NEGATIVE CONTROL ##########"
# Same directory, so quoted includes still resolve and the control fails for the
# right reason rather than on a missing fh1_trace.h.
NC="$NCDIR/nc-lognosy-tmp.cpp"
sed 's/SetFlagByName("log_noisy", "true")/SetFlagByName("log_noisy", "true"/' "$SRC" > "$NC"
if bash /work/eden-test/syntax-check-one.sh "$NC" >/work/eden-test/_scratch/nc2.log 2>&1; then
  echo "NEGATIVE CONTROL FAILED: a broken file compiled cleanly."
  rm -f "$NC"; exit 20
fi
# Grep the .err file, NOT the captured log: syntax-check-one.sh only prints
# `head -60` of it, and a real error can sit past line 60.  Checking the
# truncated copy is the same mistake as reading $LASTEXITCODE through a pipe.
NCERR=/work/out/fh1-trace/syntaxcheck-nc-lognosy-tmp.err
if ! grep -q 'nc-lognosy-tmp\.cpp.*error' "$NCERR" 2>/dev/null; then
  echo "NEGATIVE CONTROL INVALID: failed for an unrelated reason:"
  grep -m3 'error' "$NCERR" 2>/dev/null | sed 's/^/  /'
  echo "  (no error line naming the control file => not a real control)"
  rm -f "$NC"
  exit 21
fi
echo "negative control correctly FAILED on the edited line:"
grep -m2 'error' "$NCERR" | sed 's/^/  /'
rm -f "$NC"

echo
echo "########## POSITIVE: real file ##########"
bash /work/eden-test/syntax-check-one.sh "$SRC"
rc=$?
echo "REAL FILE rc=$rc"
exit $rc
