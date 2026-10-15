#!/bin/bash
export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$PATH"

echo "=== NvNotification struct ==="
grep -n -B4 -A16 'struct NvNotification\|} NvNotification' \
  /opt/devkitpro/libnx/include/switch/nvidia/ioctl.h

echo
echo "=== NvGpuChannel type ==="
grep -rn 'typedef.*NvGpuChannel\|} NvGpuChannel' \
  /opt/devkitpro/libnx/include/switch/nvidia/ | head

echo
echo "=== the single deko3d call site, with context ==="
cd /tmp && rm -f gpu_error.o
ar x /opt/devkitpro/libnx/lib/libdeko3d.a gpu_error.o
aarch64-none-elf-objdump -dr gpu_error.o 2>/dev/null \
  | grep -B12 -A8 'nvGpuChannelGetErrorNotification' | head -60
echo DONE
