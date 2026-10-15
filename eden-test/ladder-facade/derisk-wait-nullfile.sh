#!/bin/bash
# De-risk the "guest polls an object that never signals" round.
#   xboxkrnl_threading.cpp -- name the object the first time a thread waits on
#                             it. The guest polls in a 257 calls/sec loop, so an
#                             unconditional log would bury everything and be the
#                             reason the run times out; one line per handle.
#   null_file.cpp            -- report bytes read/written. Reporting SUCCESS
#                             with a zero count is what turns a cache device
#                             into a retry loop.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
SDK=/work/.local/pinyon-shift/.local/rexglue
T=/tmp/derisk5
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
 -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIC"

rc_all=0
run() {
  local label="$1" src="$2" out="$3"
  aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -fdata-sections -ffunction-sections \
    $COMMON $SDKINC -c "$src" -o "$T/$out" 2>"$T/$out.err"
  local rc=$?
  local bytes=0; [ -f "$T/$out" ] && bytes=$(stat -c%s "$T/$out")
  local diag
  diag=$(grep -cE 'error:|warning:' "$T/$out.err" 2>/dev/null); diag=${diag:-0}
  printf '  %-40s rc=%-3s obj=%-10s error/warning lines=%s\n' "$label" "$rc" "$bytes" "$diag"
  if [ "$rc" -ne 0 ] || [ "$diag" -ne 0 ]; then
    grep -E 'error:|warning:' "$T/$out.err" | head -14 | sed 's/^/      /'
    rc_all=1
  fi
}

echo "=== xboxkrnl_threading.cpp (wait-object trace) ==="
run kernel_xboxkrnl_xboxkrnl_threading.o \
    "$SDK/src/kernel/xboxkrnl/xboxkrnl_threading.cpp" kernel_xboxkrnl_xboxkrnl_threading.o

echo ""
echo "=== null_file.cpp (byte counts) ==="
run filesystem_devices_null_file.o \
    "$SDK/src/filesystem/devices/null_file.cpp" filesystem_devices_null_file.o

echo ""
echo "=== is the prebuilt null_file object actually excluded from the archive? ==="
# Reproduce the exclusion filter the link script uses.
PREBUILT=$(ls "$SDK/../generated/sdk-obj" 2>/dev/null | grep -c 'filesystem_devices_null_file.o' || echo "?")
echo "  sdk-obj contains filesystem_devices_null_file.o: $PREBUILT (must be excluded by the grep -v)"

echo ""
if [ "$rc_all" -eq 0 ]; then echo "DE-RISK OK - safe to run the full build"; else echo "DE-RISK FAILED"; fi
echo "DONE"
