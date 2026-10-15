#!/bin/bash
# Verify the reimplemented entry TU compiles, in BOTH flag configurations.
#
# Why two: fh1_switch_main_extdata.cpp is compiled into the NRO twice in practice --
# once with the census/probe flags on (the diagnostic build that produced the logs
# this project reasons about) and once with them off. The three census symbols
# fh1_pc_sample / fh1_walk_probe / fh1_watch::Count are defined ONLY in this TU, and
# with the flags off no other TU provides them, so the default build must still
# resolve them or the link dies with 83,327 undefined references.
set -u
SRC=/work/projects/nro-slimming/src/fh1_switch_main_extdata.cpp
CHK=/work/eden-test/syntax-check-one.sh

echo "=== source ==="
ls -l "$SRC"
echo "  lines: $(wc -l < "$SRC")"

echo ""
echo "=== A. census + probes ON ==="
bash "$CHK" "$SRC" -DFH1_CALL_CENSUS=1 -DFH1_HANDLE_CENSUS=1 -DFH1_GUEST_GAP=1 -DFH1_WAITER_SEARCH=1 > /tmp/on.log 2>&1
rc_on=$?
echo "  rc=$rc_on"
grep -E '^=== .*rc=' /tmp/on.log | head -3
grep -E 'error:|fatal error' /tmp/on.log | head -25
grep -E 'object:' /tmp/on.log | head -3

echo ""
echo "=== B. default flags (no -D) ==="
bash "$CHK" "$SRC" > /tmp/off.log 2>&1
rc_off=$?
echo "  rc=$rc_off"
grep -E '^=== .*rc=' /tmp/off.log | head -3
grep -E 'error:|fatal error' /tmp/off.log | head -25
grep -E 'object:' /tmp/off.log | head -3

echo ""
echo "=== verdict ==="
if [ "$rc_on" -eq 0 ] && [ "$rc_off" -eq 0 ]; then
  echo "BOTH CONFIGURATIONS COMPILE (rc=0 / rc=0)"
  exit 0
fi
echo "NOT CLEAN: on=$rc_on off=$rc_off  (full logs: /tmp/on.log /tmp/off.log)"
exit 1
