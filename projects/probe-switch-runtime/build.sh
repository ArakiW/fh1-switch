#!/usr/bin/env bash
# probe-switch-runtime/build.sh - M1-E probe build (Switch host runtime)
set -euo pipefail
cd /work/projects/probe-switch-runtime

export DEVKITPRO=/opt/devkitpro
export DEVKITARM=${DEVKITPRO}/devkitARM
export DEVKITA64=${DEVKITPRO}/devkitA64
export PATH=${DEVKITA64}/bin:${DEVKITPRO}/tools/bin:${PATH}

make -j$(nproc) 2>&1 | tee /work/projects/probe-switch-runtime/build.log

echo "=== output ==="
ls -la probe-switch-runtime.nro probe-switch-runtime.elf 2>&1