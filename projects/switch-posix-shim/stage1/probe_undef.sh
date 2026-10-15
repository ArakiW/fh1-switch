#!/bin/bash
set +e
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ELF=/work/projects/switch-posix-shim/stage1/probe.elf
{
  echo "=== total undefined symbols in probe.elf ==="
  aarch64-none-elf-nm --undefined-only "$ELF" 2>/dev/null | awk '{print $NF}' | sort -u | tee /tmp/undefs.txt | wc -l
  echo ""
  echo "=== each symbol and where it comes from ==="
  while read -r sym; do
    where=""
    for a in $DEVKITPRO/libnx/lib/libnx.a $DEVKITPRO/libnx/lib/libdeko3dd.a \
             $DEVKITPRO/devkitA64/aarch64-none-elf/lib/libc.a \
             $DEVKITPRO/devkitA64/lib/gcc/aarch64-none-elf/15.2.0/libstdc++.a \
             $DEVKITPRO/devkitA64/lib/gcc/aarch64-none-elf/15.2.0/libgcc.a \
             /work/projects/switch-posix-shim/stage1/libdeko3d_backend.a; do
      [ -f "$a" ] || continue
      if aarch64-none-elf-nm --defined-only "$a" 2>/dev/null | awk '{print $NF}' | grep -qxF "$sym"; then
        where="$where $(basename $a)"
      fi
    done
    printf "  %-50s -> %s\n" "$sym" "${where:-UNRESOLVED}"
  done < /tmp/undefs.txt
} > /work/projects/switch-posix-shim/stage1/probe_undef.txt
cat /work/projects/switch-posix-shim/stage1/probe_undef.txt