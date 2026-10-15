#!/bin/bash
# Stage 1 probe: try to compile graphics.h on Switch toolchain
set +e

export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH

SDK_INC=/work/sdk/include
NX_INC=/opt/devkitpro/libnx/include
PORT_INC=/opt/devkitpro/portlibs/switch/include

COMMON_FLAGS="-std=c++20 -fsyntax-only -DREX_PLATFORM_SWITCH=1 -I $SDK_INC -I $NX_INC -I $PORT_INC"

OUT=/work/projects/switch-posix-shim/stage1
mkdir -p "$OUT"

# Test 1: graphics.h alone (header-only TU)
cat > /tmp/test_graphics.cc <<'EOF'
#include <rex/system/interfaces/graphics.h>
EOF
echo "=== graphics.h alone ==="
aarch64-none-elf-c++ $COMMON_FLAGS /tmp/test_graphics.cc 2>&1 | tee "$OUT/graphics.h.err"
echo "EXIT=$?" | tee -a "$OUT/graphics.h.err"