#!/bin/bash
# Stage 1: precise compile-probe of the IGraphicsSystem transitive closure.
# Uses the exact flags build-sdk-aarch64.sh uses.
set +e
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
SDK=/work/sdk
OUT=/work/projects/switch-posix-shim/stage1
mkdir -p "$OUT"

# Same INC as build-sdk-aarch64.sh (only the include flags that matter for
# header probes; -march/-O2/etc. don't affect parsing).
INC="-D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET
 -I$SDK/include
 -I$SDK/include/rex/platform/switch_posix
 -isystem $DEVKITPRO/libnx/include
 -isystem $DEVKITPRO/portlibs/switch/include"

probe() {
  local label="$1"
  local body="$2"
  local src=/tmp/probe_$$.cc
  printf '%s\n' "$body" > "$src"
  local err=$("$OUT/last_err" 2>/dev/null || true)
  rm -f "$err"
  if aarch64-none-elf-g++ -std=gnu++23 -fsyntax-only -w $INC "$src" > "$OUT/${label}.err" 2>&1; then
    echo "OK    $label"
  else
    echo "FAIL  $label"
    sed -n '1,12p' "$OUT/${label}.err"
    echo "---"
  fi
  rm -f "$src"
}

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
probe ui_drawer.h               '#include <rex/ui/ui_drawer.h>'
probe kernel_state_fd           '#include <rex/system/kernel_state.h>'