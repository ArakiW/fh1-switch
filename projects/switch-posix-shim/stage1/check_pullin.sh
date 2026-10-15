#!/bin/bash
set +e
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ELFW=/work/projects/switch-posix-shim/stage1/fh1-switch-backend.elf

{
  echo "=== any 'rex_gpu' or 'deko3d' or 'IGraphicsSystem' symbols in the full ELF ==="
  aarch64-none-elf-nm -C "$ELFW" 2>/dev/null \
    | grep -iE "rex_gpu|deko3d|IGraphicsSystem" \
    | sort -u
  echo "=== backend's own obj -- was its .text pulled in? ==="
  aarch64-none-elf-nm -C "$ELFW" 2>/dev/null \
    | grep -E "fh1::deko3d::SwitchGraphicsSystem::|rex_gpu_" \
    | sort -u
} > /work/projects/switch-posix-shim/stage1/pullin_check.txt 2>&1
cat /work/projects/switch-posix-shim/stage1/pullin_check.txt