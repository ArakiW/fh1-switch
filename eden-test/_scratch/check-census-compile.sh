#!/bin/bash
# Syntax-check the TUs that carry the FH1 instruments, with every probe macro on.
# Must be run as a file: PowerShell mangles quotes and $( ) inside `docker run -c`.
set -u
DEFS="-DFH1_WAITER_SEARCH=1 -DFH1_CALL_CENSUS=1 -DFH1_GUEST_GAP=1 -DFH1_HOSTPTR_SCAN=1 -DFH1_HANDLE_CENSUS=1"
for f in /work/projects/nro-slimming/src/fh1_waiter_search.cpp \
         /work/projects/nro-slimming/src/fh1_switch_main_extdata.cpp \
         /work/projects/nro-slimming/src/fh1_guest_gap_probe.cpp; do
  b=$(basename "$f" .cpp)
  # shellcheck disable=SC2086
  bash /work/eden-test/syntax-check-one.sh "$f" $DEFS >/dev/null 2>&1
  rc=$?
  err=/work/out/fh1-trace/syntaxcheck-$b.err
  n=$(grep -c 'error:' "$err" 2>/dev/null || true)
  sz=$(stat -c%s "/work/out/fh1-trace/syntaxcheck-$b.o" 2>/dev/null || echo 0)
  echo "$b: rc=$rc error_lines=$n object=${sz}B"
  if [ "$n" != "0" ]; then grep 'error:' "$err" | head -6 | sed 's/^/    /'; fi
done
