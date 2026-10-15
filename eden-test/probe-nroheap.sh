#!/bin/bash
# probe-nroheap.sh -- find how libnx sizes the homebrew heap at startup.
# If it reads a heap_size field out of the NRO header, raising that field is a
# far cheaper way to lift the 1.0 GiB contiguous ceiling than rewriting the
# guest arena model.
set -u
echo "=== libnx source for __libnx_initheap / SetHeapSize ==="
grep -rn "svcSetHeapSize\|__libnx_initheap\|heap_size" /opt/devkitpro/libnx/switch/source/ 2>/dev/null | head -40
echo ""
echo "=== nro header struct in elf2nro / libnx nro.h ==="
for f in /opt/devkitpro/libnx/switch/nro.h /opt/devkitpro/tools/bin/elf2nro.c; do
  if [ -f "$f" ]; then echo "--- $f ---"; cat "$f"; fi
done
find /opt/devkitpro -name 'nro.h' 2>/dev/null | head
echo ""
echo "=== search whole libnx tree for the NRO header field ==="
grep -rn "0x38\|0x40" /opt/devkitpro/libnx/switch/source/init.c 2>/dev/null | head -20
sed -n '1,60p' /opt/devkitpro/libnx/switch/source/init.c 2>/dev/null
echo ""
echo "=== our NRO header bytes (first 0x60) ==="
od -A x -t x1 -N 96 /work/out/fh1-trace/fh1-switch.nro
