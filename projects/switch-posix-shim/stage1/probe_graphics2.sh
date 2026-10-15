#!/bin/bash
# Stage 1: precise compile-probe. Same INC as build-sdk-aarch64.sh.
set +e
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
SDK=/work/sdk
OUT=/work/projects/switch-posix-shim/stage1
mkdir -p "$OUT"

# Same INC shape as build-sdk-aarch64.sh, but condensed (drop the -isystem
# repetitions that the build script artificially inflates with).
INC="-D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET
 -I$SDK/include
 -I$SDK/include/rex/platform/switch_posix
 -isystem $DEVKITPRO/libnx/include
 -isystem $DEVKITPRO/portlibs/switch/include
 -I$SDK/thirdparty/fmt/include
 -I$SDK/thirdparty/spdlog/include
 -I$SDK/thirdparty/imgui
 -I$SDK/thirdparty/sdl3/include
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
 -I$SDK/thirdparty/dxbc
 -I$SDK/thirdparty/dxc
 -I$SDK/thirdparty/libmspack/cabextract/mspack
 -I$SDK/thirdparty/FFmpeg
 -I$SDK/thirdparty/libavcodec
 -I$SDK/thirdparty/libavutil
 -I$SDK/thirdparty"

probe() {
  local label="$1"
  local body="$2"
  local src=/tmp/probe.cc
  printf '%s\n' "$body" > "$src"
  local err="$OUT/${label}.err"
  if aarch64-none-elf-g++ -std=gnu++23 -fsyntax-only -w $INC "$src" > "$err" 2>&1; then
    echo "OK    $label"
  else
    echo "FAIL  $label"
    grep -m3 'error:' "$err" | sed 's|/work/sdk/include/||g' | sed 's|/opt/devkitpro/libnx/include/||g'
    echo "---"
  fi
  rm -f "$src"
}

# Headers reachable from IGraphicsSystem's TU.
probe graphics.h                '#include <rex/system/interfaces/graphics.h>'
probe xtypes.h                  '#include <rex/system/xtypes.h>'
probe types.h                   '#include <rex/types.h>'
probe assert.h                  '#include <rex/assert.h>'
probe platform.h                '#include <rex/platform.h>'
probe windowed_app_context.h     '#include <rex/ui/windowed_app_context.h>'
probe graphics_provider.h       '#include <rex/ui/graphics_provider.h>'
probe presenter.h               '#include <rex/ui/presenter.h>'
probe window.h                  '#include <rex/ui/window.h>'
probe window_sdl.h              '#include <rex/ui/window_sdl.h>'
probe imgui_dialog.h            '#include <rex/ui/imgui_dialog.h>'
probe imgui_drawer.h            '#include <rex/ui/imgui_drawer.h>'
probe ui_drawer.h               '#include <rex/ui/ui_drawer.h>'
probe immediate_drawer.h        '#include <rex/ui/immediate_drawer.h>'
probe kernel_state              '#include <rex/system/kernel_state.h>'
probe function_dispatcher       '#include <rex/runtime/function_dispatcher.h>'

# The host headers that aren't included but the deko3d backend will need:
probe syscall_dispatcher        '#include <rex/system/sysm/dispatcher.h>'
probe runtime_state             '#include <rex/runtime/runtime.h>'