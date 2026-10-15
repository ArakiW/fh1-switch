#!/bin/bash
# probe-nro2.sh -- pin down exactly which NRO header field libnx uses as the
# homebrew heap size.  If it can be raised to 4.5 GiB, the existing
# single-contiguous-arena design (and therefore the PPCFunc ABI) keeps working
# and no codegen work is needed at all.
set -u
echo "=== devkitPro nro.h ==="
cat /opt/devkitpro/libnx/include/switch/nro.h 2>/dev/null
echo ""
echo "=== libnx headers mentioning heap size / SetHeapSize ==="
grep -rn "heap_size\|SetHeapSize\|heapSize" /opt/devkitpro/libnx/switch/include/ 2>/dev/null | head -30
echo ""
echo "=== libnx.a: which object defines __libnx_initheap / references SetHeapSize ==="
cd /tmp && rm -rf nxscan && mkdir nxscan && cd nxscan
aarch64-none-elf-ar x /opt/devkitpro/libnx/lib/libnx.a 2>/dev/null
for o in *.o; do
  if aarch64-none-elf-nm "$o" 2>/dev/null | grep -qi "SetHeapSize"; then
    echo "--- $o references SetHeapSize ---"
    aarch64-none-elf-objdump -d "$o" 2>/dev/null | grep -B12 "SetHeapSize" | head -40
  fi
done
echo ""
echo "=== strings around heap in nx_init / crt ==="
for o in *.o; do
  if aarch64-none-elf-nm "$o" 2>/dev/null | grep -qi "libnx_initheap"; then
    echo "--- $o has __libnx_initheap ---"
  fi
done
