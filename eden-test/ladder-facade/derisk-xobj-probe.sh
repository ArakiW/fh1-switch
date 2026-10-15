#!/bin/bash
# De-risk the "which object is the guest really waiting on" round.
#
# This round does NOT change behaviour. It only adds a probe inside
# XObject::GetNativeObject that prints the dispatch header the host sees,
# before and after the branch decision, for the first time each address is
# resolved. That is the one measurement that settles three competing stories
# without correlating two logs:
#   1. header already had our signature -> we reused a real object
#   2. header was all zero               -> guest never initialized it
#   3. our StashHandle write did not land where the guest will look
#
# Plus one extra field on the existing wait-side trace (host=) so the guest
# address in that log can be joined to the host address in the probe log.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
SDK=/work/.local/pinyon-shift/.local/rexglue
T=/tmp/derisk-xobj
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
  printf '  %-44s rc=%-3s obj=%-10s error/warning lines=%s\n' "$label" "$rc" "$bytes" "$diag"
  if [ "$rc" -ne 0 ] || [ "$diag" -ne 0 ]; then
    grep -E 'error:|warning:' "$T/$out.err" | head -14 | sed 's/^/      /'
    rc_all=1
  fi
}

echo "=== xobject.cpp (GetNativeObject pre/post header probe) ==="
run system_xobject.o "$SDK/src/system/xobject.cpp" system_xobject.o

echo ""
echo "=== xboxkrnl_threading.cpp (wait trace gains host=) ==="
run kernel_xboxkrnl_xboxkrnl_threading.o \
    "$SDK/src/kernel/xboxkrnl/xboxkrnl_threading.cpp" kernel_xboxkrnl_xboxkrnl_threading.o

echo ""
echo "=== probe symbols actually emitted? ==="
# The helpers are static and may inline; what must survive is the printf format
# string, because that is what proves the trace call was not compiled away.
# It must also be printf-shaped: KS_TRACEF snprintf's, so a "{}" placeholder is
# emitted literally and every line comes out identical.
FMT_COUNT=$(aarch64-none-elf-strings "$T/system_xobject.o" 2>/dev/null | grep -c 'host=0x%x as_type=%d')
echo "  XOBJ printf format string in .rodata: ${FMT_COUNT} occurrence(s) (want >= 1)"
if [ "${FMT_COUNT:-0}" -lt 1 ]; then rc_all=1; fi
if aarch64-none-elf-strings "$T/system_xobject.o" 2>/dev/null | grep -q 'as_type={}'; then
  echo "  *** fmt-style {} placeholder survived into a printf macro: the probe"
  echo "  *** would print one identical literal line per call and measure nothing."
  rc_all=1
else
  echo "  no fmt-style placeholder leaked into the printf macro: good"
fi
for sym in XObjProbeFirst XObjProbeDump; do
  if aarch64-none-elf-nm -C "$T/system_xobject.o" 2>/dev/null | grep -q " $sym\$"; then
    echo "  $sym: emitted as a symbol"
  else
    echo "  $sym: inlined away (fine, the format string check above is the real one)"
  fi
done

echo ""
echo "=== wait trace gained host= ? ==="
if aarch64-none-elf-strings "$T/kernel_xboxkrnl_xboxkrnl_threading.o" 2>/dev/null \
     | grep -q 'guest={:#x} host={:#x}'; then
  echo "  KeWaitForSingleObject format string updated: yes"
else
  echo "  KeWaitForSingleObject format string updated: NO"
  rc_all=1
fi

echo ""
if [ "$rc_all" -eq 0 ]; then echo "DE-RISK OK - safe to run the full build"; else echo "DE-RISK FAILED"; fi
echo "DONE"
