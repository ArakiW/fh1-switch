#!/bin/bash
# build_v2.sh -- build guestva-probe-v2 (SVC 0x74 multi-view aliasing +
# SVC 0x73 write-watch + NEON-safe __libnx_exception_entry probe).
# Must run inside the ac-switch-builder devkitPro container; LF-only ASCII.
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
  -o "$OUT/guestva-probe-v2.elf" \
  "$HERE/probe_process_mem.c" \
  "$HERE/exception_entry_neon.s" \
  -lnx 2>&1 | head -60

elf2nro "$OUT/guestva-probe-v2.elf" "$OUT/guestva-probe-v2.nro" --nacp="$DEVKITPRO/switch_fixtures/nro_default.nacp" 2>/dev/null \
  || elf2nro "$OUT/guestva-probe-v2.elf" "$OUT/guestva-probe-v2.nro"

ls -l "$OUT/guestva-probe-v2.nro"
echo "DONE"
