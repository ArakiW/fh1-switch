#!/bin/bash
# probe-heap.sh -- find out what libnx's malloc header exposes and whether
# svcSetHeapSize is the right way to size the Switch homebrew heap.
set -u
echo "=== libnx malloc.h ==="
for h in /opt/devkitpro/libnx/switch/include/switch/services/ns.h \
         /opt/devkitpro/libnx/switch/include/switch/heap.h \
         /opt/devkitpro/libnx/switch/include/switch/runtime/heap.h; do
  if [ -f "$h" ]; then
    echo "--- $h ---"
    cat "$h"
  fi
done
echo ""
echo "=== any header declaring malloc_init / heap size ==="
grep -rln "malloc_init\|heap_size\|GetHeapSize" /opt/devkitpro/libnx/switch/include/ 2>/dev/null | head -20
echo ""
echo "=== who calls svcSetHeapSize in libnx ==="
grep -rn "svcSetHeapSize" /opt/devkitpro/libnx/switch/include/ 2>/dev/null | head -20
echo ""
echo "=== symbols in libnx.a referencing SetHeapSize / applet heap ==="
aarch64-none-elf-nm /opt/devkitpro/libnx/lib/libnx.a 2>/dev/null | grep -i "setheapsize\|malloc_init\|heap_base\|__libnx_initheap" | head -30
echo ""
echo "=== rex SDK: does shm_switch.cpp exist / what is in it ==="
sed -n '1,60p' /work/.local/pinyon-shift/.local/rexglue/src/core/shm_switch.cpp 2>/dev/null
echo ""
echo "=== rex SDK: TranslateRelative / HostToGuestVirtual ==="
grep -n "TranslateRelative" /work/.local/pinyon-shift/.local/rexglue/src/system/xmemory.cpp | head -20
