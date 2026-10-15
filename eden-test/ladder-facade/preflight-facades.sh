#!/bin/bash
# preflight-facades.sh -- verify the facade inputs and the include paths that
# build-facades.sh relies on, before committing 15 minutes of compile time.
# This script is deliberately read-only.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
GEN=/work/.local/pinyon-shift/.local/generated
SDK=/work/.local/pinyon-shift/.local/rexglue

echo "=== toolchain ==="
aarch64-none-elf-g++ --version | head -1

echo ""
echo "=== SDK thirdparty layout (matters for -I choices) ==="
for d in thirdparty thirdparty/fmt/include thirdparty/spdlog/include \
         thirdparty/xxHash thirdparty/o1heap thirdparty/o1heap/o1heap \
         thirdparty/stb thirdparty/simde thirdparty/utfcpp \
         thirdparty/utfcpp/source thirdparty/inja/include; do
  if [ -d "$SDK/$d" ]; then echo "  OK      $SDK/$d"; else echo "  MISSING $SDK/$d"; fi
done

echo ""
echo "=== module dirs ==="
for m in xmedia speech; do
  n=$(ls -1 "$GEN/$m"/pinyon_shift_recomp.*.cpp 2>/dev/null | wc -l)
  printf '  %-8s recomp TUs=%-4s init.cpp=%s\n' "$m" "$n" \
    "$(stat -c%s "$GEN/$m/pinyon_shift_init.cpp" 2>/dev/null || echo MISSING)"
  for h in pinyon_shift_pch.h pinyon_shift_funcs.h pinyon_shift_init.h; do
    [ -f "$GEN/$m/$h" ] || echo "    MISSING $h"
  done
done

echo ""
echo "=== main title reference object (built by build-all-aarch64.sh) ==="
ls -1 "$GEN/obj-aarch64"/pinyon_shift_recomp.0.o 2>/dev/null \
  && aarch64-none-elf-readelf -h "$GEN/obj-aarch64/pinyon_shift_recomp.0.o" \
       | grep -E 'Class:|Machine:' \
  || echo "  reference object absent"

echo ""
echo "=== does the main title's obj-aarch64 reference REX_GUEST_PREPLACE? ==="
aarch64-none-elf-nm -C "$GEN/obj-aarch64/pinyon_shift_recomp.0.o" 2>/dev/null \
  | head -5
echo ""
echo "DONE"
