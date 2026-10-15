#!/bin/bash
set +e
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH

ELFB=/work/projects/switch-posix-shim/stage1/fh1-switch-baseline.elf
ELFW=/work/projects/switch-posix-shim/stage1/fh1-switch-backend.elf
NROW=/work/projects/switch-posix-shim/stage1/fh1-switch.nro

{
  echo "=== full-NRO undefined count (baseline, no backend) ==="
  aarch64-none-elf-nm --undefined-only "$ELFB" 2>/dev/null | awk '{print $NF}' | sort -u | wc -l
  echo "=== full-NRO undefined count (with backend) ==="
  aarch64-none-elf-nm --undefined-only "$ELFW" 2>/dev/null | awk '{print $NF}' | sort -u | wc -l
  echo "=== .nro size ==="
  stat -c '%s' "$NROW" 2>/dev/null
  echo "=== deko3d backend symbols that made it into the full NRO ==="
  aarch64-none-elf-nm -C "$ELFW" 2>/dev/null \
    | grep -E "rex_gpu|fh1::deko3d::SwitchGraphicsSystem|IGraphicsSystem::(Setup|Shutdown|provider|presenter|SetInterruptCallback|InitializeRingBuffer|EnableReadPointerWriteBack|InitializeShaderStorage|has_presentation)" \
    | sort -u
} > /work/projects/switch-posix-shim/stage1/final_check.txt 2>&1
cat /work/projects/switch-posix-shim/stage1/final_check.txt