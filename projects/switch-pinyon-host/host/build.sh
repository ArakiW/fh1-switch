#!/usr/bin/env bash
# build.sh - compile pinyon-host via devkitPro gcc 15.2.0 + libnx in
# ac-switch-builder:latest. Output: build/pinyon_host.nro (~ same size
# as hello.nro, ~ 188 KiB; the SECTION_IMAGE_INFORMATION + weak POSIX
# syscall coverage add <1 KiB).
#
# DO NOT pass --nacp or --icon to elf2nro (devkitPro's elf2nro rejects the
# default nacptool --create output with "Failed to open input" — see
# projects/switch-pinyon-host/hello-switch/README.md for the full story).

set -euo pipefail
cd "$(dirname "$0")"

mkdir -p build

export PATH=/opt/devkitpro/devkitA64/bin:/opt/devkitpro/tools/bin:$PATH

# Write source to /tmp to avoid NTFS bind-mount line-ending quirks.
cp source/main.c /tmp/main.c

# 1. Compile
aarch64-none-elf-gcc \
    -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE \
    -O2 -Wall \
    -isystem /opt/devkitpro/libnx/include \
    -isystem /opt/devkitpro/portlibs/aarch64-none-elf/include \
    -L /opt/devkitpro/libnx/lib \
    -L /opt/devkitpro/portlibs/aarch64-none-elf/lib \
    -L /opt/devkitpro/devkitA64/aarch64-none-elf/lib \
    -c /tmp/main.c -o /tmp/main.o

# 2. Link — DO NOT add -L aarch64-none-elf/lib or -L devkitA64/aarch64-none-elf/lib
#    at link time. Those paths make the linker pick the non-PIC libgcc.a from
#    gcc 15.2.0, which triggers "read-only segment has dynamic relocations"
#    against switch.specs. (Same pitfall as hello-switch.)
aarch64-none-elf-gcc \
    -specs=/opt/devkitpro/libnx/switch.specs \
    -g -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE \
    -L /opt/devkitpro/portlibs/switch/lib \
    -L /opt/devkitpro/libnx/lib \
    -Wl,--nx-module-name=pinyon_host \
    /tmp/main.o -ldeko3d -lnx -o build/pinyon_host.elf

# 3. elf2nro wrap
cp build/pinyon_host.elf /tmp/pinyon_host.elf
elf2nro /tmp/pinyon_host.elf build/pinyon_host.nro

echo "OK: build/pinyon_host.nro"
od -A x -t x1 -N 16 build/pinyon_host.nro | head -1
ls -la build/pinyon_host.nro