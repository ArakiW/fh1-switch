#!/bin/bash
# Stage 4: build libdeko3d_backend.a (uses real IGraphicsSystem base) and
# try to static-link it into the full NRO.
set +e
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
SDK=/work/sdk
SRC=/work/projects/m3-deko3d-backend-skeleton/source
OUT=/work/projects/switch-posix-shim/stage1
mkdir -p "$OUT"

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

echo "=== build libdeko3d_backend.a ==="
LIB_OBJ="$OUT/lib_obj"
mkdir -p "$LIB_OBJ"
for src in deko3d_init.cpp deko3d_graphics_system.cpp; do
  obj="$LIB_OBJ/${src%.cpp}.o"
  if aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -c $INC \
       "$SRC/$src" -o "$obj" > "$OUT/build_${src%.cpp}.log" 2>&1; then
    echo "  ok    $src  -> $(stat -c%s "$obj" 2>/dev/null || echo 0) B"
  else
    echo "  FAIL  $src"
    sed -n '1,30p' "$OUT/build_${src%.cpp}.log"
    exit 1
  fi
done
aarch64-none-elf-ar rcs "$OUT/libdeko3d_backend.a" $LIB_OBJ/*.o 2>&1
echo "  archive: $OUT/libdeko3d_backend.a  $(stat -c%s $OUT/libdeko3d_backend.a 2>/dev/null || echo 0) B"
echo ""
echo "=== nm libdeko3d_backend.a (defined) ==="
aarch64-none-elf-nm --defined-only "$OUT/libdeko3d_backend.a" 2>&1 | head -40
echo ""
echo "=== nm libdeko3d_backend.a (undefined) ==="
aarch64-none-elf-nm --undefined-only "$OUT/libdeko3d_backend.a" 2>&1 | sort -u