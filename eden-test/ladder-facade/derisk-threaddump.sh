#!/bin/bash
# De-risk the guest thread-state dump.
#   kernel_state.cpp/h -- added KernelState::SnapshotThreads() so the title can
#                         ask "what is every thread doing" without a private
#                         member. A stalled guest and a busy one produce nearly
#                         identical logs otherwise.
#   fh1_switch_main_extdata.cpp
#                      -- dump_thread_states() on the heartbeat.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
GEN=/work/.local/pinyon-shift/.local/generated
SDK=/work/.local/pinyon-shift/.local/rexglue
SL=/work/projects/nro-slimming
T=/tmp/derisk4
rm -rf "$T" && mkdir -p "$T"

SDKINC="-isystem $DEVKITPRO/libnx/include -isystem $DEVKITPRO/portlibs/switch/include
 -I$SDK/include -I$SDK/src -I$SDK/include/rex/platform/switch_posix
 -I$SDK/thirdparty -I$SDK/thirdparty/fmt/include
 -I$SDK/thirdparty/spdlog/include -I$SDK/thirdparty/xxHash
 -I$SDK/thirdparty/o1heap/o1heap -I$SDK/thirdparty/stb
 -I$SDK/thirdparty/simde -I$SDK/thirdparty/utfcpp/source
 -I$SDK/thirdparty/inja/include -I$SDK/thirdparty/catch2
 -I$SDK/thirdparty/imgui -I$SDK/thirdparty/sdl3/include
 -I$SDK/thirdparty/libmspack/cabextract/mspack
 -I$SDK/thirdparty/FFmpeg -I$SDK/thirdparty/libavcodec -I$SDK/thirdparty/libavutil"

COMMON="-D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -DREXGLUE_BUILD_CONFIG=\"Release\"
 -DFH1_GAME_ROOT=\"sdmc:/switch/fh1\"
 -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIC"

rc_all=0
run() {
  local label="$1" src="$2" out="$3" extra="$4"
  aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -fdata-sections -ffunction-sections \
    $COMMON $extra $SDKINC -c "$src" -o "$T/$out" 2>"$T/$out.err"
  local rc=$?
  local bytes=0; [ -f "$T/$out" ] && bytes=$(stat -c%s "$T/$out")
  local diag
  diag=$(grep -cE 'error:|warning:' "$T/$out.err" 2>/dev/null); diag=${diag:-0}
  printf '  %-26s rc=%-3s obj=%-10s error/warning lines=%s\n' "$label" "$rc" "$bytes" "$diag"
  if [ "$rc" -ne 0 ] || [ "$diag" -ne 0 ]; then
    grep -E 'error:|warning:' "$T/$out.err" | head -14 | sed 's/^/      /'
    rc_all=1
  fi
}

echo "=== kernel_state.cpp (SnapshotThreads) ==="
run system_kernel_state.o "$SDK/src/system/kernel_state.cpp" system_kernel_state.o ""

echo ""
echo "=== title (dump_thread_states) ==="
run main "$SL/src/fh1_switch_main_extdata.cpp" main.o "-I$GEN/default -I$SL/src"

echo ""
echo "=== is SnapshotThreads actually defined? ==="
if [ -f "$T/system_kernel_state.o" ]; then
  aarch64-none-elf-nm -C --defined-only "$T/system_kernel_state.o" 2>/dev/null \
    | grep -i 'SnapshotThreads' | sed 's/^/  /' || echo "  (not found)"
fi

echo ""
if [ "$rc_all" -eq 0 ]; then echo "DE-RISK OK - safe to run the full build"; else echo "DE-RISK FAILED"; fi
echo "DONE"
