#!/bin/bash
set +e
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH

# Where does each of the nv* / errorApplication* symbols actually live?
{
  echo "=== libnx.a ==="
  aarch64-none-elf-nm --defined-only $DEVKITPRO/libnx/lib/libnx.a 2>/dev/null \
    | grep -E " T (nvMap|nvGpu|nvAddress|nvLib|errorApplication|nvFence|nvGpfifo|nvIoctl|nvMap|nvDrv)" \
    | sed 's/^/  /'
  echo "=== libc.a ==="
  aarch64-none-elf-nm --defined-only $DEVKITPRO/devkitA64/aarch64-none-elf/lib/libc.a 2>/dev/null \
    | grep -E " T (nvMap|nvGpu|nvAddress|nvLib|errorApplication|nvFence|nvGpfifo|nvIoctl)" \
    | sed 's/^/  /'
  echo "=== libdeko3dd.a (its own undefs) ==="
  aarch64-none-elf-nm --undefined-only $DEVKITPRO/libnx/lib/libdeko3dd.a 2>/dev/null \
    | awk '{print $NF}' | sort -u | sed 's/^/  /'
} > /work/projects/switch-posix-shim/stage1/nv_check.txt
cat /work/projects/switch-posix-shim/stage1/nv_check.txt | head -120