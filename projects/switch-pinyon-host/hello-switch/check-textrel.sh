#!/usr/bin/env bash
set -uo pipefail
export PATH=/opt/devkitpro/devkitA64/bin:/opt/devkitpro/tools/bin:$PATH
cd "$(dirname "$0")"

echo "=== hello.elf: TEXTREL/RELRO check ==="
aarch64-none-elf-readelf -l build/hello.elf | grep -E "TEXTREL|RELRO|GNU_STACK"
echo ""
echo "=== hello-nodeko3d.elf: TEXTREL/RELRO check ==="
aarch64-none-elf-readelf -l build/hello-nodeko3d.elf | grep -E "TEXTREL|RELRO|GNU_STACK"
echo ""
echo "=== Full program headers for hello.elf ==="
aarch64-none-elf-readelf -l build/hello.elf
echo ""
echo "=== Check what .data.rel.ro looks like (the suspect section) ==="
aarch64-none-elf-objdump -h build/hello.elf | grep -E "data.rel.ro|got|rodata"
echo ""
echo "=== Compare sizes ==="
ls -la build/hello.nro build/hello-nodeko3d.nro build/hello.elf build/hello-nodeko3d.elf