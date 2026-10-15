#!/bin/bash
# build.sh -- build the guestva-probe NRO.  Must run inside the devkitPro
# container; keep this file LF-only and pure ASCII.
set -eu
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="$HERE/out"
mkdir -p "$OUT"

aarch64-none-elf-gcc -std=gnu11 -O1 -Wall -Wextra \
  -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft \
  -D__SWITCH__ \
  -isystem $DEVKITPRO/libnx/include \
  -specs=$DEVKITPRO/libnx/switch.specs \
  -L $DEVKITPRO/libnx/lib -L $DEVKITPRO/portlibs/switch/lib \
  -fPIE -Wl,-z,nopack-relative-relocs -Wl,--gc-sections \
  -o "$OUT/guestva-probe.elf" "$HERE/main.c" \
  -lnx 2>&1 | head -40

elf2nro "$OUT/guestva-probe.elf" "$OUT/guestva-probe.nro" --nacp="$DEVKITPRO/switch_fixtures/nro_default.nacp" 2>/dev/null \
  || elf2nro "$OUT/guestva-probe.elf" "$OUT/guestva-probe.nro"

ls -l "$OUT/guestva-probe.nro"
echo "DONE"
