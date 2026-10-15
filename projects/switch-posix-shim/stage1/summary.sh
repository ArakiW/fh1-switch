#!/bin/bash
set +e
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
LIB=/work/projects/switch-posix-shim/stage1/libdeko3d_backend.a
{
  echo "=== libdeko3d_backend.a: defined text symbols ==="
  aarch64-none-elf-nm --defined-only -C "$LIB" 2>/dev/null \
    | awk '$2=="T" || $2=="W"' \
    | awk '{print $NF}' \
    | sort -u
  echo ""
  echo "=== same: undefined (should be exactly libnx+libdeko3dd+libstdc++-resolvable) ==="
  aarch64-none-elf-nm --undefined-only -C "$LIB" 2>/dev/null \
    | awk '{print $NF}' \
    | sort -u
} > /work/projects/switch-posix-shim/stage1/backend_summary.txt
cat /work/projects/switch-posix-shim/stage1/backend_summary.txt