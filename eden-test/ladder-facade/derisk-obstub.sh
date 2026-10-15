#!/bin/bash
# De-risk the two TUs changed for the "guest loads content then stalls" round.
#   xboxkrnl_ob.cpp  -- __imp__ObReferenceObject promoted from a void stub to a
#                       real export. A void stub left the guest with an
#                       undefined r3, which is worse than no implementation.
#   xboxkrnl_rtl.cpp -- unchanged this round, compiled as a control so the
#                       result proves the flag set still works.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
SDK=/work/.local/pinyon-shift/.local/rexglue
T=/tmp/derisk3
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
  # grep -c prints 0 AND exits 1 when there are no matches, so `|| echo 0` would
  # append a second 0 and every comparison below would read "0\n0". Capture it
  # once, defaulting, instead of appending a fallback.
  diag=$(grep -cE 'error:|warning:' "$T/$out.err" 2>/dev/null); diag=${diag:-0}
  printf '  %-34s rc=%-3s obj=%-10s error/warning lines=%s\n' "$label" "$rc" "$bytes" "$diag"
  if [ "$rc" -ne 0 ] || [ "$diag" -ne 0 ]; then
    grep -E 'error:|warning:' "$T/$out.err" | head -12 | sed 's/^/      /'
    rc_all=1
  fi
}

echo "=== xboxkrnl_ob.cpp ==="
run kernel_xboxkrnl_xboxkrnl_ob.o \
    "$SDK/src/kernel/xboxkrnl/xboxkrnl_ob.cpp" kernel_xboxkrnl_xboxkrnl_ob.o

echo ""
echo "=== xboxkrnl_rtl.cpp (control) ==="
run kernel_xboxkrnl_xboxkrnl_rtl.o \
    "$SDK/src/kernel/xboxkrnl/xboxkrnl_rtl.cpp" kernel_xboxkrnl_xboxkrnl_rtl.o

echo ""
echo "=== is ObReferenceObject now a real export and not a stub? ==="
if [ -f "$T/kernel_xboxkrnl_xboxkrnl_ob.o" ]; then
  aarch64-none-elf-nm --defined-only "$T/kernel_xboxkrnl_xboxkrnl_ob.o" 2>/dev/null \
    | grep -E 'ObReferenceObject|ObDereferenceObject' | sed 's/^/  /'
fi

echo ""
if [ "$rc_all" -eq 0 ]; then echo "DE-RISK OK - safe to run the full build"; else echo "DE-RISK FAILED"; fi
echo "DONE"
