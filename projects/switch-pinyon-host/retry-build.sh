#!/usr/bin/env bash
set -uo pipefail
cd /work/.local/rexglue-sdk/out/build/switch-attempt-step0j
ninja rexgpu-xenos 2>&1 | grep -E "FAILED|error:" | head -20
echo "==="
ninja rexgpu-xenos 2>&1 | tail -5