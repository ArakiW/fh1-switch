#!/usr/bin/env bash
# inspect.sh - check what files m3 build produced
set -uo pipefail
export PATH=/opt/devkitpro/tools/bin:/opt/devkitpro/devkitA64/bin:$PATH
cd /work
ls
echo '--- build dir ---'
ls build/ 2>/dev/null
echo '--- make output ---'
make 2>&1 | tail -15
echo '--- after make ---'
ls -la m3-c-fh1-shader-test* 2>/dev/null
echo '--- elf check ---'
test -f m3-c-fh1-shader-test.elf && od -An -tx1 -N 32 m3-c-fh1-shader-test.elf || echo "no elf"