#!/usr/bin/env bash
# Does Citron actually boot a homebrew in this container? Use a known-good AC
# NRO as the control so a failure means "harness broken", not "NRO broken".
set -uo pipefail
CITRON=/citron
export CITRON_HOME=$CITRON
WORK=/work/sp
BUDGET="${1:-25}"

echo "=== prereqs ==="
bash "$WORK/emu-citron.sh" prereq
echo

echo "=== install control NRO (AC-SWITCH v6, known to boot) ==="
bash "$WORK/emu-citron.sh" put "$CITRON/ac_switch_v6_fpie.nro" actest
echo

echo "=== run headless, ${BUDGET}s budget ==="
cd "$CITRON" || exit 1
export PATH="$CITRON:$PATH"
NRO="$CITRON/user/nand/user/Contents/0100000000010000/actest/actest.nro"
timeout "${BUDGET}s" ./citron-cmd.exe -g "$NRO" > /tmp/citron.out 2>&1
rc=$?
echo "--- exit $rc (124 = timeout, i.e. it kept running) ---"
echo
echo "=== captured output (last 40 lines) ==="
tail -40 /tmp/citron.out
echo
echo "=== line count: $(wc -l < /tmp/citron.out) ==="
