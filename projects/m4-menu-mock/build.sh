#!/usr/bin/env bash
set -euo pipefail
cd /work/projects/m4-menu-mock
export PATH="/opt/devkitpro/tools/bin:/opt/devkitpro/devkitA64/bin:${PATH}"
export DEVKITPRO=/opt/devkitpro
mkdir -p build
make 2>&1 | tail -10
echo ""
echo "=== artifacts ==="
ls -la m4-menu-mock.{nro,elf,nacp} 2>/dev/null || true