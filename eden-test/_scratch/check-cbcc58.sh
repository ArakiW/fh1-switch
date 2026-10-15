#!/bin/sh
# Host-TU negative control for the sub_82CBCC58 register probe.
#
# The guest TU (pinyon_shift_recomp.64.cpp) is NOT checked here.  Two attempts to
# reproduce the guest build's -I list by hand both failed (rc=127 no compiler on
# PATH, then rc=1 missing fmt/format.h, then missing rex/ppc.h) -- every one of them
# a hand-built approximation of a thing that already exists in
# build-all-aarch64.sh.  The real build script IS the check for the guest side;
# reconstructing its flags is strictly worse than running it.
set -u
HOST=/work/projects/nro-slimming/src/fh1_switch_main_extdata.cpp
NCDIR=$(dirname "$HOST")

echo "########## NEGATIVE CONTROL: host TU ##########"
NC="$NCDIR/nc-cbcc58-tmp.cpp"
# Break something that still exists in the HOST file.  This used to target
# fh1_cbcc::kStride, which the ring-policy rewrite removed -- so the sed became a
# no-op, the copy was identical, and the control reported INVALID rather than
# silently "passing".  Pick the breakage from what is in the file TODAY.
sed 's/fh1_cbcc::kRing/fh1_cbcc::kRing +/' "$HOST" > "$NC"
if cmp -s "$HOST" "$NC"; then
  echo "NEGATIVE CONTROL INVALID: the sed changed nothing."
  rm -f "$NC"; exit 22
fi
if bash /work/eden-test/syntax-check-one.sh "$NC" >/work/eden-test/_scratch/nc4.err 2>&1; then
  echo "NEGATIVE CONTROL FAILED: a broken file compiled cleanly."
  rm -f "$NC"; exit 20
fi
NCERR=/work/out/fh1-trace/syntaxcheck-nc-cbcc58-tmp.err
if ! grep -q 'nc-cbcc58-tmp\.cpp.*error' "$NCERR" 2>/dev/null; then
  echo "NEGATIVE CONTROL INVALID: failed for an unrelated reason:"
  grep -m3 'error' "$NCERR" 2>/dev/null | sed 's/^/  /'
  rm -f "$NC"; exit 21
fi
echo "host negative control correctly FAILED:"
grep -m2 'error' "$NCERR" | sed 's/^/  /'
rm -f "$NC"

echo
echo "########## POSITIVE: host TU ##########"
bash /work/eden-test/syntax-check-one.sh "$HOST"
rc=$?
echo "HOST REAL rc=$rc"
exit $rc
