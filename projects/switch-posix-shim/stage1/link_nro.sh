#!/bin/bash
# Stage 4: relink the full NRO with libdeko3d_backend.a added.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
SDK=/work/sdk
GEN=/work/.local/pinyon-shift/.local/generated
OUT=/work/projects/switch-posix-shim/stage1
mkdir -p "$OUT"

BACKEND="$OUT/libdeko3d_backend.a"
if [ ! -f "$BACKEND" ]; then
  echo "missing $BACKEND -- run build_backend.sh first"
  exit 1
fi

echo "########## 1. baseline link (no backend) -- reproduce link-deko3d2.sh ##########"
aarch64-none-elf-g++ \
  -specs=$DEVKITPRO/libnx/switch.specs \
  -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE \
  -Wl,--nx-module-name=fh1-switch \
  -Wl,-z,nopack-relative-relocs \
  -L "$GEN/ffbuild" \
  -L $DEVKITPRO/portlibs/switch/lib \
  -L $DEVKITPRO/libnx/lib \
  -o "$OUT/fh1-switch-baseline.elf" \
  -Wl,--start-group "$GEN/fh1-switch/librexglue.a" "$GEN/fh1-switch/librexguest.a" \
  "$GEN"/ffbuild/libavcodec.a "$GEN"/ffbuild/libavutil.a \
  "$GEN/fh1-switch/fh1_switch_main.o" \
  -Wl,--end-group \
  -lavcodec -lavutil -lm -lnx -ldeko3dd 2>"$OUT/baseline_link.err"
RC=$?
if [ $RC -eq 0 ]; then
  echo "  baseline LINK OK"
  aarch64-none-elf-size "$OUT/fh1-switch-baseline.elf" | sed 's/^/    /'
else
  echo "  baseline LINK FAILED (rc=$RC)  undefined=$(grep -c 'undefined reference' "$OUT/baseline_link.err" 2>/dev/null || echo 0)"
  sed -n "s/.*undefined reference to \`\([^']*\)'.*/    \1/p" "$OUT/baseline_link.err" 2>/dev/null | sort -u | head -30 | sed 's/^/  /'
  cp "$OUT/baseline_link.err" "$OUT/baseline_link_err.txt"
fi

echo ""
echo "########## 2. add libdeko3d_backend.a to the link ##########"
aarch64-none-elf-g++ \
  -specs=$DEVKITPRO/libnx/switch.specs \
  -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE \
  -Wl,--nx-module-name=fh1-switch \
  -Wl,-z,nopack-relative-relocs \
  -L "$GEN/ffbuild" \
  -L $DEVKITPRO/portlibs/switch/lib \
  -L $DEVKITPRO/libnx/lib \
  -o "$OUT/fh1-switch-backend.elf" \
  -Wl,--start-group "$GEN/fh1-switch/librexglue.a" "$GEN/fh1-switch/librexguest.a" \
  "$GEN"/ffbuild/libavcodec.a "$GEN"/ffbuild/libavutil.a \
  "$BACKEND" \
  "$GEN/fh1-switch/fh1_switch_main.o" \
  -Wl,--end-group \
  -lavcodec -lavutil -lm -lnx -ldeko3dd 2>"$OUT/backend_link.err"
RC=$?
if [ $RC -eq 0 ]; then
  echo "  with-backend LINK OK"
  aarch64-none-elf-size "$OUT/fh1-switch-backend.elf" | sed 's/^/    /'
else
  echo "  with-backend LINK FAILED (rc=$RC)"
  echo "  --- first 30 undefineds ---"
  sed -n "s/.*undefined reference to \`\([^']*\)'.*/    \1/p" "$OUT/backend_link.err" 2>/dev/null | sort -u | head -30 | sed 's/^/  /'
  echo "  --- defined-by-backend symbols (did the archive get pulled in?) ---"
  aarch64-none-elf-nm -C "$GEN/fh1-switch/librexglue.a" 2>/dev/null | grep -E "rex_gpu|rex_gpu_create|SwitchGraphicsSystem" | sed 's/^/    /'
  cp "$OUT/backend_link.err" "$OUT/backend_link_err.txt"
fi

echo ""
echo "########## 3. elf2nro ##########"
if [ -f "$OUT/fh1-switch-backend.elf" ]; then
  elf2nro "$OUT/fh1-switch-backend.elf" "$OUT/fh1-switch.nro" \
    --nacp="$GEN/fh1-switch/fh1-switch.nacp" 2>"$OUT/elf2nro.err" \
    && echo "  NRO OK  $(stat -c%s $OUT/fh1-switch.nro 2>/dev/null || echo 0) B" \
    || { echo "  elf2nro FAILED"; head -10 "$OUT/elf2nro.err"; }
fi

echo ""
echo "########## 4. confirm deko3d backend symbols made it into the ELF ##########"
if [ -f "$OUT/fh1-switch-backend.elf" ]; then
  echo "  --- rex_gpu_create / IGraphicsSystem overrides ---"
  aarch64-none-elf-nm -C "$OUT/fh1-switch-backend.elf" 2>/dev/null \
    | grep -E "rex_gpu|fh1::deko3d::SwitchGraphicsSystem|IGraphicsSystem" \
    | sed 's/^/    /'
fi
echo "DONE"