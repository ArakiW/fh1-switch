#!/usr/bin/env bash
# build-nodeko3d.sh - minimal Switch homebrew WITHOUT deko3d dependency.
# Used to test if -ldeko3d link is what crashes hello.nro on HOS 22.x.
#
# If this hello.nro loads but the original one didn't, deko3d was the cause.
set -euo pipefail
cd "$(dirname "$0")"

mkdir -p build

export PATH=/opt/devkitpro/devkitA64/bin:/opt/devkitpro/tools/bin:$PATH

cat > /tmp/hello-nodeko3d.c << 'EOF'
#include <stdio.h>
#include <switch.h>
int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    consoleInit(NULL);
    printf("hello (no deko3d link)\n");
    printf("press HOME to exit\n");
    while (appletMainLoop()) {
        padUpdate(nullptr);
    }
    consoleExit(nullptr);
    return 0;
}
EOF

# Compile + Link (NO -ldeko3d)
aarch64-none-elf-gcc \
    -specs=/opt/devkitpro/libnx/switch.specs \
    -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE \
    -O2 -Wall \
    -isystem /opt/devkitpro/libnx/include \
    -L /opt/devkitpro/portlibs/switch/lib \
    -L /opt/devkitpro/libnx/lib \
    -Wl,--nx-module-name=hello-nodeko3d \
    /tmp/hello-nodeko3d.c -lnx -o build/hello-nodeko3d.elf

cp build/hello-nodeko3d.elf /tmp/hello-nodeko3d.elf
elf2nro /tmp/hello-nodeko3d.elf build/hello-nodeko3d.nro

echo "OK: build/hello-nodeko3d.nro"
od -A x -t x1 -N 16 build/hello-nodeko3d.nro | head -1
ls -la build/hello-nodeko3d.nro