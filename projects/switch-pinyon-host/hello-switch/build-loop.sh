#!/usr/bin/env bash
# build-loop.sh - compile + link + elf2nro wrap for Switch .nro
# (loop variant: stays in appletMainLoop, no PLUS exit).
set -euo pipefail
cd "$(dirname "$0")"

mkdir -p build

export PATH=/opt/devkitpro/devkitA64/bin:/opt/devkitpro/tools/bin:$PATH

cat > /tmp/hello.c << 'EOF'
#include <stdio.h>
#include <switch.h>

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    consoleInit(NULL);
    printf("hello from switch-pinyon-host demo\n");
    printf("press HOME to exit (PLUS is reserved for game start)\n");
    printf("argv[0] = %s\n", argv[0]);

    // appletMainLoop() returns false when HOS signals exit (HOME button,
    // sleep, focus loss, etc.). We do NOT break on PLUS — PLUS is reserved
    // for game-start semantics, same physical button HBL uses to launch
    // homebrew. Press HOME (or wait for sleep) to exit.
    while (appletMainLoop()) {
        padUpdate(nullptr);
    }

    consoleExit(nullptr);
    return 0;
}
EOF

# 1. Compile (aarch64-none-elf PIE)
aarch64-none-elf-gcc \
    -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE \
    -O2 -Wall \
    -isystem /opt/devkitpro/libnx/include \
    -isystem /opt/devkitpro/portlibs/aarch64-none-elf/include \
    -L /opt/devkitpro/libnx/lib \
    -L /opt/devkitpro/portlibs/aarch64-none-elf/lib \
    -L /opt/devkitpro/devkitA64/aarch64-none-elf/lib \
    -c /tmp/hello.c -o /tmp/hello.o

# 2. Link
aarch64-none-elf-gcc \
    -specs=/opt/devkitpro/libnx/switch.specs \
    -g -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE \
    -L /opt/devkitpro/portlibs/switch/lib \
    -L /opt/devkitpro/libnx/lib \
    -Wl,--nx-module-name=hello \
    /tmp/hello.o -ldeko3d -lnx -o build/hello.elf

# 3. Wrap
cp build/hello.elf /tmp/hello.elf
elf2nro /tmp/hello.elf build/hello.nro

echo "OK: build/hello.nro"
od -A x -t x1 -N 16 build/hello.nro | head -1
ls -la build/hello.nro