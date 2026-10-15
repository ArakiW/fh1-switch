#!/usr/bin/env bash
# Why does linking -ldeko3d break a libnx NRO that boots fine without it?
# 1. Does libdeko3d.a carry .init_array / .ctors entries (run before main)?
# 2. What do our pinyon_host and m3 ELFs actually contain in .init_array?
# 3. Does the working fh1test1 differ?
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH

echo "=============== 1. libdeko3d.a object list ==============="
aarch64-none-elf-ar t $DEVKITPRO/libnx/lib/libdeko3d.a

echo ""
echo "=============== 2. any object with .init_array / .ctors? ==============="
tmp=/tmp/dk3
rm -rf $tmp; mkdir -p $tmp
cd $tmp
aarch64-none-elf-ar x $DEVKITPRO/libnx/lib/libdeko3d.a
for o in *.o; do
  secs=$(aarch64-none-elf-readelf -S "$o" 2>/dev/null | grep -oE '\.(init_array|ctors|init|preinit_array)' | sort -u | tr '\n' ' ')
  [ -n "$(echo "$secs" | tr -d ' ')" ] && echo "  $o : $secs"
done

echo ""
echo "=============== 3. per-section grep across all deko3d objects ==============="
found=0
for o in *.o; do
  if aarch64-none-elf-readelf -S "$o" 2>/dev/null | grep -qE '\.init_array|\.ctors|\.preinit_array'; then
    echo "  >>> $o has ctor/array sections"
    aarch64-none-elf-readelf -S "$o" | grep -E 'init_array|ctors|preinit' 
    found=1
  fi
done
[ $found -eq 0 ] && echo "  (none — deko3d has NO static constructors)"

echo ""
echo "=============== 4. .init_array contents in our ELFs ==============="
for elf in /work/sp/build/fh1test1.elf /work/sp/host/build/pinyon_host.elf; do
  if [ -f "$elf" ]; then
    echo "--- $elf ---"
    aarch64-none-elf-readelf -S "$elf" | grep -E 'init_array|fini_array|\.init|\.fini|bss|data' 
    echo "  symbols in .init_array region:"
    aarch64-none-elf-nm "$elf" | grep -iE 'frame_dummy|global_ctors|__libc_init_array' || true
  fi
done

echo ""
echo "=============== 5. what libdeko3d pulls in: undefined syms we must satisfy ==============="
for o in *.o; do
  u=$(aarch64-none-elf-nm -u "$o" 2>/dev/null | grep -oE 'nvsdk|nv[A-Z]|dk[A-Z]' | sort -u | tr '\n' ' ')
  [ -n "$u" ] && echo "  $o : $u"
done | head -30

echo ""
echo "=============== 6. TLS usage in deko3d (libnx soft-TLS can fault) ==============="
for o in *.o; do
  t=$(aarch64-none-elf-readelf -S "$o" 2>/dev/null | grep -cE '\.tdata|\.tbss')
  [ "$t" -gt 0 ] && echo "  $o uses TLS"
done | head -20

echo ""
echo "=============== 7. sizes: deko3d adds how much? ==============="
ls -la $DEVKITPRO/libnx/lib/libdeko3d.a $DEVKITPRO/libnx/lib/libdeko3dd.a
ls -la /work/sp/build/fh1test1.elf /work/sp/host/build/pinyon_host.elf 2>/dev/null
