#!/usr/bin/env bash
# Build + run M3-C translator unit tests in fh1-rexglue-host.
set -euo pipefail
cd /work/projects/m3-xenos-glsl-translator

make -j$(nproc) 2>&1 | tee /work/projects/m3-xenos-glsl-translator/build.log
echo ""
echo "==> test"
make test 2>&1 | tail -25