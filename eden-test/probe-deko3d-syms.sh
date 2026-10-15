#!/bin/bash
# What deko3d and libnx actually provide, straight out of the builder image.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"

echo "=== deko3d libraries ==="
find / -name 'libdeko3d*' -o -name 'deko3d*.a' 2>/dev/null | head -20

echo
echo "=== deko3d headers (dkQueue.h / dkCmdBuf.h) ==="
find / -name 'dkQueue.h' -o -name 'dkQueueMaker.h' 2>/dev/null | head -10

echo
echo "=== libnx: does nvGpuChannelGetErrorNotification exist, and how is it declared? ==="
H="$DEVKITPRO/libnx/switch/include"
ls "$H" 2>/dev/null | head -5
grep -rn 'nvGpuChannelGetErrorNotification' "$H" 2>/dev/null | head -20

echo
echo "=== libnx.a: is that symbol defined in the archive? ==="
LIBNX=$(find / -name 'libnx.a' 2>/dev/null | head -1)
echo "libnx: $LIBNX"
if [ -n "$LIBNX" ]; then
  aarch64-none-elf-nm --defined-only "$LIBNX" 2>/dev/null | grep -i 'ErrorNotification' | head -10
  echo "--- undefined refs to it across libnx ---"
  aarch64-none-elf-nm -u "$LIBNX" 2>/dev/null | grep -i 'ErrorNotification' | head -10
fi

echo
echo "=== deko3d lib: which symbols reference it? ==="
DEKO=$(find / -name 'libdeko3d.a' 2>/dev/null | head -1)
echo "deko3d: $DEKO"
if [ -n "$DEKO" ]; then
  echo "--- undefined (what deko3d needs from the platform) ---"
  aarch64-none-elf-nm -u "$DEKO" 2>/dev/null | grep -iE 'ErrorNotification|nvGpu' | head -20
fi

echo
echo "=== is nvGpuChannelGetErrorNotification an inline in a header? ==="
grep -rn 'static inline.*GetErrorNotification\|GetErrorNotification' "$DEVKITPRO/libnx/switch/include/switch/services/nv.h" 2>/dev/null | head -20
echo "DONE"
