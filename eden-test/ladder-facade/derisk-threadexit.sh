#!/bin/bash
# De-risk the thread-exit trace.
#   xthread.cpp -- one line per XThread::Exit naming the thread and the guest PC
#                  it died on.
#
# Why: the guest reached NtCreateSemaphore and then polled that semaphore with
# timeout=0 forever, but never called NtReleaseSemaphore. The release therefore
# belonged to a sibling thread, and the heartbeat dump only shows LIVE threads.
# A worker that dies quietly is invisible, so "the worker finished but the
# release is a stub" and "the worker died before releasing" look identical until
# you log the exit.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
SDK=/work/.local/pinyon-shift/.local/rexglue
T=/tmp/derisk6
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

aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -fdata-sections -ffunction-sections \
  -D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -DREXGLUE_BUILD_CONFIG=\"Release\" \
  -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft \
  $SDKINC -c "$SDK/src/system/xthread.cpp" -o "$T/system_xthread.o" 2>"$T/xthread.err"
RC=$?
DIAG=$(grep -cE 'error:|warning:' "$T/xthread.err" 2>/dev/null); DIAG=${DIAG:-0}
BYTES=0; [ -f "$T/system_xthread.o" ] && BYTES=$(stat -c%s "$T/system_xthread.o")
printf '  system_xthread.o  rc=%s  obj=%s  error/warning lines=%s\n' "$RC" "$BYTES" "$DIAG"
if [ "$RC" -ne 0 ] || [ "$DIAG" -ne 0 ]; then
  grep -E 'error:|warning:' "$T/xthread.err" | head -14 | sed 's/^/      /'
  echo "DE-RISK FAILED"; exit 1
fi
echo "DE-RISK OK"
echo "DONE"
