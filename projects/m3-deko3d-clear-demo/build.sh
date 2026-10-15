#!/usr/bin/env bash
# build.sh - build m3-deko3d-clear-demo inside ac-switch-builder:latest
set -euo pipefail
cd /work/projects/m3-deko3d-clear-demo
make 2>&1 | tee build/build.log
echo "=== output ==="
ls -la m3-deko3d-clear-demo.elf m3-deko3d-clear-demo.nso 2>/dev/null || \
    ls -la m3-deko3d-clear-demo.elf 2>/dev/null || \
    echo "(no elf produced; see build.log)"