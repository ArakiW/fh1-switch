#!/usr/bin/env bash
# build-rexglue-switch.sh - attempt cmake configure for ReXGlue SDK on Switch
# in ac-switch-builder-llvm18. This script is the NEXT STEP after the
# hello-switch + pinyon_host demos build PASS, and it exposes the actual
# gap to Pinyon Shift on Switch: the D3D12 / Vulkan backends have no
# Switch equivalent yet (Switch has deko3d and NVN, not D3D12 or
# Vulkan-with-presentation).
#
# Expected outcome: cmake configure fails with a list of subsystem
# dependencies that don't exist on Switch. We will look at the failure
# to scope the Switch HAL work (estimated 4-6 weeks of Pinyon Shift
# native port after that).

set -uo pipefail

REXSDK="/work/.local/rexglue-sdk"
TOOLCHAIN="/work/projects/switch-pinyon-host/cmake/aarch64-none-elf-switch.cmake"
BUILDDIR="${REXSDK}/out/build/switch-attempt-1"

cd "${REXSDK}" || exit 1

export PATH="/opt/llvm-18/bin:/opt/devkitpro/devkitA64/bin:/opt/devkitpro/tools/bin:$PATH"
export DEVKITPRO=/opt/devkitpro

mkdir -p "${BUILDDIR}"
cd "${BUILDDIR}"

echo "=== cmake configure (Switch target, both backends OFF) ==="
cmake -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="${TOOLCHAIN}" \
    -DREXGLUE_USE_D3D12=OFF \
    -DREXGLUE_USE_VULKAN=OFF \
    -DREXGLUE_ENABLE_TRACY=OFF \
    -DREXGLUE_ENABLE_FIDELITYFX=OFF \
    "${REXSDK}" 2>&1 | tail -60
echo "exit=$?"

echo ""
echo "=== summary of subsystem detection ==="
echo "If cmake configure reached 'Configuring done', the Switch toolchain"
echo "is syntactically OK and we can move on to 'cmake --build'."
echo "If it failed, capture the failing subsystem name from the last 30"
echo "lines and add it to PINYON_HOST_README.md as the next blocker."