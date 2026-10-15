#!/usr/bin/env bash
cd /work/projects/m3-c-fh1-shader-test-v2
export PATH="/opt/devkitpro/tools/bin:/opt/devkitpro/devkitA64/bin:$PATH"

echo "=== Use objdump -s to dump vert .o .rodata.* section in hex ==="
aarch64-none-elf-objdump -s -j .rodata.fh1_bentley_paint_vs_dksh build/fh1_bentley_paint.vs.dksh.o | head -25
echo ""
echo "=== frag .o same ==="
aarch64-none-elf-objdump -s -j .rodata.color_red_fsh_dksh build/color_red_fsh.dksh.o | head -20

echo ""
echo "=== Compare against source dksh first 16 bytes ==="
echo -n "vert source: "
od -A x -t x1 -N 16 source/fh1_bentley_paint.vs.dksh | head -1
echo -n "frag source: "
od -A x -t x1 -N 16 source/color_red_fsh.dksh | head -1