#!/usr/bin/env bash
set -euo pipefail
cd /work/projects/m2-host-fault-test
make -j$(nproc) 2>&1 | tee /work/projects/m2-host-fault-test/build.log
echo "==> test"
make test 2>&1 | tail -20