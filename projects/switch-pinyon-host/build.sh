#!/usr/bin/env bash
# build.sh - configure + build Pinyon Shift for Nintendo Switch
# in ac-switch-builder docker.
set -euo pipefail

WORK="/work/projects/switch-pinyon-host"
REXSDK="/work/.local/rexglue-sdk"
PS="/work/.local/pinyon-shift"

cd "$WORK"

mkdir -p out/switch
cd out/switch

echo "=== cmake configure (Pinyon Shift + Switch toolchain) ==="
cmake \
  -DCMAKE_TOOLCHAIN_FILE="$WORK/cmake/aarch64-none-elf-gcc.cmake" \
  -DREXSDK_DIR="$REXSDK" \
  "$PS" 2>&1 | tail -30

echo "=== cmake build ==="
cmake --build . 2>&1 | tail -30 || true