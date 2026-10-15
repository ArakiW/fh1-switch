#!/usr/bin/env bash
# build-with-nacp.sh - Build hello.nro WITH nacptool --create + elf2nro --nacp
# to embed proper ASET block (icon + NACP) like real working Switch NROs.
#
# This is what was missing: my prior hello.nro had no ASET block, so modern
# HBL silently refused to launch it. Reference: AC-SWITCH release/v44's
# package_v44_switch.sh uses exactly this pattern.
set -euo pipefail
cd "$(dirname "$0")"

export PATH=/opt/devkitpro/devkitA64/bin:/opt/devkitpro/tools/bin:$PATH

mkdir -p build
mkdir -p build/nacp-out

cat > /tmp/hello.c << 'EOF'
#include <stdio.h>
#include <switch.h>
int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    consoleInit(NULL);
    printf("hello from switch-pinyon-host demo (with nacp)\n");
    printf("press HOME to exit\n");
    while (appletMainLoop()) { padUpdate(nullptr); }
    consoleExit(nullptr);
    return 0;
}
EOF

# 1. Compile + link.
#   Key flags (from AC-SWITCH runtime/platform/switch/CMakeLists.txt lines 182-195):
#   -fPIE at LINK time (already there)
#   -specs=switch.specs (already there)
#   -Wl,-z,nopack-relative-relocs  AFTER -specs, OVERRIDES switch.specs default DT_RELR.
#     Without this, modern gcc emits DT_RELR which old hbloader (Nx-Scorpio) can't apply,
#     and the NRO faults instantly with a blank screen ("device-confirmed" per AC-SWITCH).
#   --defsym=__nx_heap_size=0x20000000  explicit 512 MiB heap for big apps.
#     For hello/pinyon_host this is overkill but harmless.
aarch64-none-elf-gcc \
    -specs=/opt/devkitpro/libnx/switch.specs \
    -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE \
    -O2 -Wall \
    -isystem /opt/devkitpro/libnx/include \
    -L /opt/devkitpro/portlibs/switch/lib \
    -L /opt/devkitpro/libnx/lib \
    -Wl,--nx-module-name=hello \
    -Wl,-z,nopack-relative-relocs \
    -Wl,--defsym=__nx_heap_size=0x20000000 \
    /tmp/hello.c -lnx -o build/hello-nacp.elf

# 2. Create real NACP via nacptool (16 KB with proper fields, NOT zero-padded garbage)
nacptool --create "Hello Switch" "FH1-Switch" "0.1.0" \
    build/nacp-out/hello.nacp \
    --titleid=0x0100000000001001

# 3. elf2nro with --nacp to embed ASET block (icon + NACP) at end of NRO
elf2nro build/hello-nacp.elf build/hello-with-nacp.nro \
    --nacp=build/nacp-out/hello.nacp

# 4. Verify ASET magic is present
python3 - <<'PY'
import sys
data = open("build/hello-with-nacp.nro", "rb").read()
print(f"size = {len(data)} bytes")
aset_pos = data.find(b'ASET')
print(f"ASET magic at offset: 0x{aset_pos:x}" if aset_pos >= 0 else "ASET magic: NOT FOUND")
print(f"NRO0@0x10 = {data[0x10:0x14]!r}")
print("OK" if data[0x10:0x14] == b"NRO0" and aset_pos >= 0 else "FAIL")
PY

ls -la build/hello-with-nacp.nro build/nacp-out/hello.nacp