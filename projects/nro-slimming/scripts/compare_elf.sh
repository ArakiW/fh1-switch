#!/bin/bash
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH

echo "=== SLIM-EXT ELF (out/fh1-slim-extdata) ==="
aarch64-none-elf-size -A /work/out/fh1-slim-extdata/fh1-switch.elf | head -30

echo ""
echo "=== BASELINE ELF (out/fh1-slim == v0.2.0-O2) ==="
aarch64-none-elf-size -A /work/.local/pinyon-shift/.local/generated/fh1-switch/fh1-switch.elf | head -30