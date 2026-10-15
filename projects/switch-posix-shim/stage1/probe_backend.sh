#!/bin/bash
# Stage 1+3: compile the deko3d backend with the real IGraphicsSystem base.
set +e
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
SDK=/work/sdk
SRC=/work/projects/m3-deko3d-backend-skeleton/source
OUT=/work/projects/switch-posix-shim/stage1
mkdir -p "$OUT"

# Same INC as build-sdk-aarch64.sh, condensed.
INC="-D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET
 -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft
 -I$SDK/include
 -I$SDK/include/rex/platform/switch_posix
 -isystem $DEVKITPRO/libnx/include
 -isystem $DEVKITPRO/portlibs/switch/include
 -I$SDK/thirdparty/fmt/include
 -I$SDK/thirdparty/spdlog/include
 -I$SDK/thirdparty/imgui
 -I$SDK/thirdparty/xxHash
 -I$SDK/thirdparty/o1heap/o1heap
 -I$SDK/thirdparty/stb
 -I$SDK/thirdparty/simde
 -I$SDK/thirdparty/utfcpp/source
 -I$SDK/thirdparty/inja/include
 -I$SDK/thirdparty/inja/third_party/include
 -I$SDK/thirdparty/tomlplusplus/include
 -I$SDK/thirdparty/catch2
 -I$SDK/thirdparty/disruptorplus/include
 -I$SDK/thirdparty/renderdoc
 -I$SDK/thirdparty/tracy
 -I$SDK/thirdparty/cli11/include
 -I$SDK/thirdparty/cli11
 -I$SDK/thirdparty/glslang
 -I$SDK/thirdparty/spirv-headers
 -I$SDK/thirdparty/spirv-tools/include
 -I$SDK/thirdparty/vulkan-headers/include
 -I$SDK/thirdparty/sdl3/include
 -I$SDK/thirdparty/dxbc
 -I$SDK/thirdparty/dxc
 -I$SDK/thirdparty/libmspack/cabextract/mspack
 -I$SDK/thirdparty/FFmpeg
 -I$SDK/thirdparty/libavcodec
 -I$SDK/thirdparty/libavutil
 -I$SDK/thirdparty"

# Step 1: just the deko3d backend translation unit.
echo "=== compile deko3d_graphics_system.cpp (syntax only) ==="
if aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -fsyntax-only \
     $INC "$SRC/deko3d_graphics_system.cpp" > "$OUT/backend_syntax.err" 2>&1; then
  echo "  OK"
else
  echo "  FAIL"
  sed -n '1,40p' "$OUT/backend_syntax.err"
fi
echo ""

echo "=== compile deko3d_graphics_system.cpp (full .o) ==="
if aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -c \
     $INC "$SRC/deko3d_graphics_system.cpp" -o "$OUT/deko3d_graphics_system.o" \
     > "$OUT/backend_full.err" 2>&1; then
  echo "  OK"
  aarch64-none-elf-nm -C "$OUT/deko3d_graphics_system.o" 2>&1 | head -40
  echo "  --- undefineds (will need to be resolved at link) ---"
  aarch64-none-elf-nm -u "$OUT/deko3d_graphics_system.o" 2>&1
else
  echo "  FAIL"
  sed -n '1,40p' "$OUT/backend_full.err"
fi