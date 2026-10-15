#!/bin/bash
# De-risk the two TUs changed for the "guest got as far as loading content" round.
# The full build is ~30 minutes; a mistake in either of these should cost two
# minutes instead.
#
#   xboxkrnl_rtl.cpp   -- RtlLeaveCriticalSection now logs the owner mismatch
#                         instead of asserting, so the run continues and the log
#                         says which of the three possible causes it was.
#   fh1_switch_main_extdata.cpp
#                      -- Runtime now gets the update:/cache: constructor
#                         arguments it was silently dropping.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
GEN=/work/.local/pinyon-shift/.local/generated
SDK=/work/.local/pinyon-shift/.local/rexglue
SL=/work/projects/nro-slimming
T=/tmp/derisk2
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
  local bytes=0
  [ -f "$T/$out" ] && bytes=$(stat -c%s "$T/$out")
  local diag=0
  grep -cE 'error:|warning:' "$T/$out.err" >/dev/null 2>&1 && diag=$(grep -cE 'error:|warning:' "$T/$out.err")
  printf '  %-18s rc=%-3s obj=%-10s error/warning lines=%s\n' "$label" "$rc" "$bytes" "$diag"
  if [ "$rc" -ne 0 ] || [ "$diag" -ne 0 ]; then
    echo "    --- first diagnostics ---"
    grep -E 'error:|warning:' "$T/$out.err" | head -12 | sed 's/^/      /'
    rc_all=1
  fi
}

echo "=== xboxkrnl_rtl.cpp ==="
run kernel_xboxkrnl_rtl "$SDK/src/kernel/xboxkrnl/xboxkrnl_rtl.cpp" \
    kernel_xboxkrnl_xboxkrnl_rtl.o ""

echo ""
echo "=== title ==="
run main "$SL/src/fh1_switch_main_extdata.cpp" main.o "-I$GEN/default -I$SL/src"

echo ""
echo "=== does the title now build the update:/cache: device paths? ==="
echo ""
# The device names update: and cache: live in the SDK, not here, and the title
# only supplies the host directories. A strings check for them was tried and
# removed: it was a false negative (the title concatenates "/update", not
# "update:") and it left this script unparseable. The compile above is the
# check that actually matters; the runtime log is where the device shows up.
echo ""
if [ "$rc_all" -eq 0 ]; then echo "DE-RISK OK - safe to run the full build"; else echo "DE-RISK FAILED"; fi
echo "DONE"
