#!/usr/bin/env bash
# build-proven.sh - rebuild pinyon_host + m3 with the EXACT recipe proven to boot
# on real Switch (fh1test1.nro). Differences from earlier attempts:
#   1. single aarch64-none-elf-gcc invocation (no separate -c step) — avoids
#      picking up non-PIC libgcc from the compile step's -L paths
#   2. NO --defsym=__nx_heap_size (absolute symbol -> libnx deref -> _start abort)
#   3. nacptool --create + elf2nro --nacp= (real ASET block)
#   4. -Wl,-z,nopack-relative-relocs (classic RELA, most conservative encoding)
set -euo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
COMMON="-specs=$DEVKITPRO/libnx/switch.specs $ARCH -O2 -Wall
        -isystem $DEVKITPRO/libnx/include
        -L $DEVKITPRO/portlibs/switch/lib -L $DEVKITPRO/libnx/lib"

echo "############ 1/2  pinyon_host ############"
HOSTDIR="${HOSTDIR:-/work/host}"
cd "$HOSTDIR"
mkdir -p build
cp source/main.c /tmp/pinyon_main.c
# shellcheck disable=SC2086
aarch64-none-elf-gcc $COMMON \
    -Wl,--nx-module-name=pinyon_host \
    -Wl,-z,nopack-relative-relocs \
    /tmp/pinyon_main.c -ldeko3d -lnx -o build/pinyon_host.elf

nacptool --create "Pinyon Host" "FH1" "0.1.0" build/pinyon_host.nacp --titleid=0x0100000000001002
elf2nro build/pinyon_host.elf build/pinyon_host.nro --nacp=build/pinyon_host.nacp

echo "--- verify ---"
aarch64-none-elf-readelf -h build/pinyon_host.elf | grep -E "Machine|Type"
aarch64-none-elf-nm build/pinyon_host.elf | grep -w __nx_heap_size || echo "no heap override (good)"
if aarch64-none-elf-readelf -l build/pinyon_host.elf | grep -q TEXTREL; then echo "TEXTREL PRESENT (bad)"; else echo "TEXTREL none (good)"; fi
python3 -c "
d=open('build/pinyon_host.nro','rb').read(); a=d.find(b'ASET')
print(f'  size={len(d)}  NRO0={d[0x10:0x14]!r}  ASET={\"0x%x\"%a if a>=0 else \"MISSING\"}')"

echo ""
echo "############ 2/2  m3-c-fh1-shader-test ############"
M3DIR="${M3DIR:-}"
if [ -n "$M3DIR" ] && [ -d "$M3DIR/source" ]; then
  cd "$M3DIR"
  # reuse the .o files the Makefile already produced (bin2o outputs)
  mkdir -p build
  rm -f build/*.d build/*.lst
  # make only compiles+links; we override the link by doing it ourselves after
  make 2>&1 | tail -3 || true
  # our own single-invocation link over the compiled objects
  # include every .o (fh1_shader_test.o + the two bin2o-generated *.dksh.o
  # which define fh1_bentley_paint_vs_dksh / fh1_drop_shadow_03_ps_dksh)
  # shellcheck disable=SC2086
  aarch64-none-elf-gcc $COMMON -I"$M3DIR/build" \
      -Wl,--nx-module-name=m3shader \
      -Wl,-z,nopack-relative-relocs \
      build/*.o -ldeko3d -lnx -o m3-proven.elf
  nacptool --create "M3 Shader Test" "FH1" "0.1.0" m3-proven.nacp --titleid=0x0100000000001003
  elf2nro m3-proven.elf m3-proven.nro --nacp=m3-proven.nacp
  echo "--- verify ---"
  aarch64-none-elf-nm m3-proven.elf | grep -w __nx_heap_size || echo "no heap override (good)"
  python3 -c "
d=open('m3-proven.nro','rb').read(); a=d.find(b'ASET')
print(f'  size={len(d)}  NRO0={d[0x10:0x14]!r}  ASET={\"0x%x\"%a if a>=0 else \"MISSING\"}')"
else
  echo "  SKIP (set M3DIR to the m3 project dir; it needs source/ + build/*.dksh.o)"
fi