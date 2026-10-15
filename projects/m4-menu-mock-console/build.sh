#!/usr/bin/env bash
# projects/m4-menu-mock-console/build.sh
#
# Cross-build m4-menu-mock-console.nro inside ac-switch-builder.
# Mirrors AC-SWITCH's docker invocation (see E:\AI\AC-SWITCH\
# devkitPro_Switch_Docker_FIXED_v3.cmd) so the toolchain is the
# one the user already trusts.
set -euo pipefail

cd "$(dirname "$0")"

echo "=== m4-menu-mock-console: docker build ==="
echo "Image: ac-switch-builder:latest"
echo "PWD:   $(pwd)"
echo ""

docker run --rm \
    -v "$(pwd -W):/project" \
    -w /project \
    ac-switch-builder:latest \
    bash -lc 'make clean && make'

echo ""
echo "=== Build complete ==="
ls -lh build/m4-menu-mock-console.nro 2>/dev/null || true
echo ""
echo "Install on Eden sdmc:"
echo "  cp build/m4-menu-mock-console.nro '<EDEN>/user/sdmc/switch/'"
echo "Launch in Eden: File > Load File (Ctrl+O) > pick the .nro"