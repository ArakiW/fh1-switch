#!/usr/bin/env bash
# projects/m4-menu-mock-v36/build.sh
#
# Cross-build m4-menu-mock-v36.nro inside ac-switch-builder.
# Same toolchain v36 uses (see AC-SWITCH/cmake/switch.toolchain.cmake).
set -euo pipefail

cd "$(dirname "$0")"

echo "=== m4-menu-mock-v36: docker build (v36-pattern dual path) ==="
echo "Image: ac-switch-builder:latest"
echo ""

docker run --rm \
    -v "$(pwd -W):/project" \
    -w /project \
    ac-switch-builder:latest \
    bash -lc 'make clean && make'

echo ""
echo "=== Build complete ==="
ls -lh build/m4-menu-mock-v36.nro 2>/dev/null || true
echo ""
echo "Install on Eden sdmc:"
echo "  cp build/m4-menu-mock-v36.nro '<EDEN>/user/sdmc/switch/'"
echo "Launch in Eden: eden-cli.exe '<path-to-nro>'"