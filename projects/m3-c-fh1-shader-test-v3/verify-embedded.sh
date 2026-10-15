#!/usr/bin/env bash
cd /work/projects/m3-c-fh1-shader-test-v3
export PATH="/opt/devkitpro/tools/bin:/opt/devkitpro/devkitA64/bin:$PATH"

echo "=== vert .o .rodata.fh1_bentley_paint_vs_dksh ==="
aarch64-none-elf-objdump -s -j .rodata.fh1_bentley_paint_vs_dksh build/fh1_bentley_paint.vs.dksh.o

echo ""
echo "=== red_fsh .o .rodata.color_red_fsh_dksh ==="
aarch64-none-elf-objdump -s -j .rodata.color_red_fsh_dksh build/color_red_fsh.dksh.o

echo ""
echo "=== green_fsh .o .rodata.color_green_fsh_dksh ==="
aarch64-none-elf-objdump -s -j .rodata.color_green_fsh_dksh build/color_green_fsh.dksh.o

echo ""
echo "=== source first 16 B ==="
echo "vert: $(od -A x -t x1 -N 16 source/fh1.bentley.vs.dksh | head -1)"
echo "red : $(od -A x -t x1 -N 16 source/color_red_fsh.dksh | head -1)"
echo "green: $(od -A x -t x1 -N 16 source/color_green_fsh.dksh | head -1)"