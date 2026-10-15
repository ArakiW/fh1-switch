#!/bin/bash
# Syntax-check the one SDK TU that carries the out-parameter readback, with the real
# flags link-trace.sh uses for $REBUILD entries.  A full build is 45 minutes; this is
# the only cheap way to know the edit is real before spending that.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"
SDK=/work/.local/pinyon-shift/.local/rexglue
GEN=/work/.local/pinyon-shift/.local/generated
BE=/work/projects/m3-deko3d-backend-skeleton
OUT=/work/out/fh1-trace
mkdir -p "$OUT"
INC="-D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -DREXGLUE_BUILD_CONFIG=\"Release\"
 -DFH1_SETUP_MARKS -DFH1_HANDLE_CENSUS=1
 -DREX_GUEST_PREPLACE_ADDR=0x182000000ull -DREX_GUEST_PREPLACE2_ADDR=0x183620000ull
 -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIC
 -I$SDK -I$SDK/include -I$SDK/src -I$SDK/include/rex/platform/switch_posix
 -isystem $DEVKITPRO/libnx/include -isystem $DEVKITPRO/portlibs/switch/include
 -I$GEN/default
 -I$SDK/thirdparty -I$SDK/thirdparty/fmt/include -I$SDK/thirdparty/spdlog/include
 -I$SDK/thirdparty/xxHash -I$SDK/thirdparty/o1heap/o1heap -I$SDK/thirdparty/stb
 -I$SDK/thirdparty/simde -I$SDK/thirdparty/utfcpp/source -I$SDK/thirdparty/inja/include
 -I$SDK/thirdparty/catch2 -I$SDK/thirdparty/imgui -I$SDK/thirdparty/sdl3/include
 -I$SDK/thirdparty/libmspack/cabextract/mspack -I$SDK/thirdparty/FFmpeg
 -I$SDK/thirdparty/libavcodec -I$SDK/thirdparty/libavutil"
cd "$SDK" || exit 1
aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -c src/system/xmemory.cpp $INC \
  -o "$OUT/syntaxcheck-xmemory.o" 2>"$OUT/syntaxcheck-xmemory.err"
rc=$?
n=$(grep -c 'error:' "$OUT/syntaxcheck-xmemory.err" 2>/dev/null || true)
echo "xmemory.cpp: rc=$rc error_lines=$n object=$(stat -c%s "$OUT/syntaxcheck-xmemory.o" 2>/dev/null || echo 0)B"
if [ "$n" != "0" ]; then grep 'error:' "$OUT/syntaxcheck-xmemory.err" | head -8 | sed 's/^/    /'; fi
# POSITIVE CONTROL: the new log string must be in the object.
if [ "$rc" -eq 0 ] && aarch64-none-elf-strings "$OUT/syntaxcheck-xmemory.o" 2>/dev/null | grep -q 'AR grant base='; then
  echo "  POSITIVE CONTROL ok: the readback line is in the object"
else
  echo "  POSITIVE CONTROL FAILED"; rc=1
fi
# NEGATIVE CONTROL
if aarch64-none-elf-strings "$OUT/syntaxcheck-xmemory.o" 2>/dev/null | grep -q 'AR grant base=NOPE'; then
  echo "  NEGATIVE CONTROL FAILED"; rc=1
else
  echo "  NEGATIVE CONTROL ok"
fi
exit $rc
