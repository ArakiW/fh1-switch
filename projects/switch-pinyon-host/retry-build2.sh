#!/usr/bin/env bash
set +e
cd /work/.local/rexglue-sdk/out/build/switch-attempt-step0k
ninja rexgpu-xenos 2>&1 | grep -E "FAILED|fatal" | head -10
echo "==="
ninja rexgpu-xenos 2>&1 | grep -E "error|fatal" | head -10
echo "==="
ninja rexgpu-xenos 2>&1 | tail -3