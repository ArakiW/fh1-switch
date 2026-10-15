#!/usr/bin/env bash
# build-with-nacp.sh - pinyon_host.nro WITH ASET (nacp) embedded, like AC-SWITCH release.
set -euo pipefail
cd "$(dirname "$0")"

export PATH=/opt/devkitpro/devkitA64/bin:/opt/devkitpro/tools/bin:$PATH

mkdir -p build build/nacp-out

cp source/main.c /tmp/main.c

# Compile
aarch64-none-elf-gcc \
    -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE \
    -O2 -Wall \
    -isystem /opt/devkitpro/libnx/include \
    -isystem /opt/devkitpro/portlibs/aarch64-none-elf/include \
    -L /opt/devkitpro/libnx/lib \
    -L /opt/devkitpro/portlibs/aarch64-none-elf/lib \
    -L /opt/devkitpro/devkitA64/aarch64-none-elf/lib \
    -c /tmp/main.c -o /tmp/main.o

# Link
aarch64-none-elf-gcc \
    -specs=/opt/devkitpro/libnx/switch.specs \
    -g -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE \
    -L /opt/devkitpro/portlibs/switch/lib \
    -L /opt/devkitpro/libnx/lib \
    -Wl,--nx-module-name=pinyon_host \
    -Wl,-z,nopack-relative-relocs \
    -Wl,--defsym=__nx_heap_size=0x20000000 \
    /tmp/main.o -ldeko3d -lnx -o build/pinyon_host.elf

# nacptool + elf2nro --nacp
nacptool --create "Pinyon Host" "FH1-Switch" "0.1.0" \
    build/nacp-out/pinyon_host.nacp \
    --titleid=0x0100000000001002

elf2nro build/pinyon_host.elf build/pinyon_host-with-nacp.nro \
    --nacp=build/nacp-out/pinyon_host.nacp

python3 - <<'PY'
import sys
data = open("build/pinyon_host-with-nacp.nro", "rb").read()
aset_pos = data.find(b'ASET')
print(f"size = {len(data)} bytes, ASET@0x{aset_pos:x}" if aset_pos >= 0 else f"FAIL: ASET NOT FOUND")
PY
ls -la build/pinyon_host-with-nacp.nro