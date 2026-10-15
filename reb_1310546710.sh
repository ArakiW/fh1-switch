#!/usr/bin/env bash
export PATH=/opt/devkitpro/devkitA64/bin:$PATH
cd /work/projects/m3-deko3d-backend-skeleton
# 不删 .elf（已经被前次 build 覆盖），只 rebuild 一次
make clean > /dev/null 2>&1 || true
make > /dev/null 2>&1
echo "=== files ==="
ls -la m3-deko3d-backend-skeleton.elf m3-deko3d-backend-skeleton.nso
echo "=== PT_LOAD ==="
aarch64-none-elf-readelf -l m3-deko3d-backend-skeleton.elf | grep -E "There are|^  LOAD"