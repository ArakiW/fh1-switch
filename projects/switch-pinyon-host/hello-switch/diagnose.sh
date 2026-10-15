#!/usr/bin/env bash
# diagnose.sh - check ELF for TEXTREL and dynamic deps
set -uo pipefail
export PATH=/opt/devkitpro/devkitA64/bin:/opt/devkitpro/tools/bin:$PATH
cd "$(dirname "$0")"

echo "=== hello.elf (with -ldeko3d) ==="
aarch64-none-elf-readelf -d build/hello.elf
echo ""
echo "=== hello-nodeko3d.elf (NO deko3d) ==="
aarch64-none-elf-readelf -d build/hello-nodeko3d.elf
echo ""
echo "=== relocations in hello.elf (first 30) ==="
aarch64-none-elf-readelf --relocs build/hello.elf 2>&1 | head -30
echo ""
echo "=== relocations in hello-nodeko3d.elf (first 30) ==="
aarch64-none-elf-readelf --relocs build/hello-nodeko3d.elf 2>&1 | head -30
echo ""
echo "=== Where in segment does reloc live? ==="
echo "hello.elf:"
aarch64-none-elf-objdump -h build/hello.elf 2>&1 | grep -E "(.text|.rodata|.data|.got|.bss|\.rela)"