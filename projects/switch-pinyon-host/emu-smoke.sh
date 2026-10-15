#!/usr/bin/env bash
# Verify the Eden-based test harness works end to end with a known-good NRO.
# fh1-demo.nro renders on real hardware; if Eden at least LOADS it and reaches
# deko3d init (or faults in a recognisable place), the harness is usable for
# "does it load / does it fault early" questions even though Eden cannot render
# deko3d (NVN is stubbed).
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
NRO="${1:-E:/AI/FH1_SWITCH/projects/switch-demos/hbl/fh1-demo.nro}"
NAME="${2:-fh1demo}"

echo "=== harness smoke test ==="
bash "$HERE/emu-edenvm.sh" list | head -20
echo
echo "=== install $NRO ==="
bash "$HERE/emu-edenvm.sh" put "$NRO" "$NAME" || exit 1
echo
echo "=== run ==="
bash "$HERE/emu-edenvm.sh" run "$NAME" 20
