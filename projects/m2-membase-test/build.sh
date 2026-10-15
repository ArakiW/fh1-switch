#!/usr/bin/env bash
# M2-A/B unit test runner (Linux host)
set -euo pipefail
cd /work/projects/m2-membase-test

echo "==> configure (nothing to do for Makefile build)"
echo "==> build"
make -j$(nproc) 2>&1 | tee /work/projects/m2-membase-test/build.log

echo ""
echo "==> test"
make test 2>&1 | tail -20