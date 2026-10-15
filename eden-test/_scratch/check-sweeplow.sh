#!/bin/sh
# Single-TU check for the separate low-address sweep budget.
# The PCH did NOT change this time, so only the host TU is recompiled -- no 236-TU
# guest rebuild needed.
set -u
SRC=/work/projects/nro-slimming/src/fh1_switch_main_extdata.cpp
NCDIR=$(dirname "$SRC")

echo "########## NEGATIVE CONTROL ##########"
NC="$NCDIR/nc-sweeplow-tmp.cpp"
sed 's/g_sweep_low_hits.fetch_add(1u/g_sweep_low_hits.fetch_add(1u/' "$SRC" > "$NC"
# break it properly: drop a closing paren
sed -i 's/g_sweep_low_hits.fetch_add(1u, std::memory_order_relaxed) + 1u;/g_sweep_low_hits.fetch_add(1u, std::memory_order_relaxed + 1u;/' "$NC"
if bash /work/eden-test/syntax-check-one.sh "$NC" >/work/eden-test/_scratch/nc3.err 2>&1; then
  echo "NEGATIVE CONTROL FAILED: a broken file compiled cleanly."
  rm -f "$NC"; exit 20
fi
NCERR=/work/out/fh1-trace/syntaxcheck-nc-sweeplow-tmp.err
if ! grep -q 'nc-sweeplow-tmp\.cpp.*error' "$NCERR" 2>/dev/null; then
  echo "NEGATIVE CONTROL INVALID: failed for an unrelated reason:"
  grep -m3 'error' "$NCERR" 2>/dev/null | sed 's/^/  /'
  rm -f "$NC"; exit 21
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
