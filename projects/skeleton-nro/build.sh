#!/usr/bin/env bash
# skeleton-nro/build.sh
# 在 ac-switch-builder docker 内编 skeleton-nro (M1-C probe)
set -euo pipefail

cd /work/projects/skeleton-nro

# devkitPro 路径（ac-switch-builder 内固定）
export DEVKITPRO=/opt/devkitpro
export DEVKITARM=${DEVKITPRO}/devkitARM
export DEVKITA64=${DEVKITPRO}/devkitA64
export PATH=${DEVKITA64}/bin:${DEVKITPRO}/tools/bin:${PATH}

# 跑 make（devkitPro 标准 rules 自动用 elf2nro 生成 .nro）
make -j$(nproc) 2>&1 | tee /work/projects/skeleton-nro/build.log

echo "=== output ==="
ls -la skeleton-nro.nro skeleton-nro.elf 2>&1
file skeleton-nro.nro 2>&1 || true