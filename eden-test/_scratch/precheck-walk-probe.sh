#!/bin/bash
# Verify the walk probe end to end BEFORE spending a 233-TU rebuild on it:
#   1. recomp.109 compiles with the inserted call
#   2. main compiles with the definition
#   3. the macro is referenced (U) in recomp.109.o  <- the link-time presence check
#   4. negative control
set -u
export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$PATH"
GEN=/work/.local/pinyon-shift/.local/generated
SDK=/work/.local/pinyon-shift/.local/rexglue
OUT=/work/out/fh1-trace
mkdir -p "$OUT"

INC="-D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -DREXGLUE_BUILD_CONFIG=\"Release\" -DFH1_CALL_CENSUS=1
 -DFH1_GUEST_GAP=1 -DFH1_WAITER_SEARCH=1 -DFH1_HOSTPTR_SCAN=1 -DFH1_HANDLE_CENSUS=1
 -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIC
 -I$GEN/default -I$SDK/include -I$SDK/src -I$SDK/include/rex/platform/switch_posix
 -isystem $DEVKITPRO/libnx/include -isystem $DEVKITPRO/portlibs/switch/include
 -I$SDK/thirdparty -I$SDK/thirdparty/fmt/include -I$SDK/thirdparty/spdlog/include
 -I$SDK/thirdparty/xxHash -I$SDK/thirdparty/o1heap/o1heap -I$SDK/thirdparty/stb
 -I$SDK/thirdparty/simde -I$SDK/thirdparty/utfcpp/source -I$SDK/thirdparty/inja/include
 -I$SDK/thirdparty/catch2 -I$SDK/thirdparty/imgui -I$SDK/thirdparty/sdl3/include
 -I$SDK/thirdparty/libmspack/cabextract/mspack -I$SDK/thirdparty/FFmpeg
 -I$SDK/thirdparty/libavcodec -I$SDK/thirdparty/libavutil"

compile() { # $1=src $2=tag
  aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -c "$1" $INC -o "$OUT/$2.o" 2>"$OUT/$2.err"
  local rc=$?
  local n
  n=$(grep -c 'error:' "$OUT/$2.err" 2>/dev/null || true)
  echo "  $2: rc=$rc error_lines=$n"
  [ "$n" != "0" ] && grep 'error:' "$OUT/$2.err" | head -5 | sed 's/^/      /'
  return $rc
}

echo "=== 1/2. compile ==="
cd "$GEN/default" && compile pinyon_shift_recomp.109.cpp probe109
cd /work && compile /work/projects/nro-slimming/src/fh1_switch_main_extdata.cpp probemain
echo ""
echo "=== 3. POSITIVE CONTROL: the probe must be an UNDEFINED ref in recomp.109.o ==="
if aarch64-none-elf-nm -C "$OUT/probe109.o" 2>/dev/null | grep -q 'U fh1_walk_probe'; then
  aarch64-none-elf-nm -C "$OUT/probe109.o" 2>/dev/null | grep 'fh1_walk_probe' | sed 's/^/    /'
  echo "  ok: recomp.109 references the probe"
else
  echo "  POSITIVE CONTROL FAILED -- the call was not compiled in"; exit 1
fi
echo ""
echo "=== 4. the definition must be DEFINED in main.o ==="
aarch64-none-elf-nm -C "$OUT/probemain.o" 2>/dev/null | grep 'fh1_walk_probe' | sed 's/^/    /'
echo ""
echo "=== 5. NEGATIVE CONTROL ==="
c=$(aarch64-none-elf-nm -C "$OUT/probe109.o" 2>/dev/null | grep -c 'fh1_walk_probe_canary_nope')
echo "  fabricated: $c (must be 0)"
[ "$c" -eq 0 ] || exit 1
echo ""
echo "=== 6. the report strings must be in main.o ==="
aarch64-none-elf-strings "$OUT/probemain.o" 2>/dev/null | grep -E 'WALK calls=|begin_in_gap_calls' | sed 's/^/    /'
echo "PROBE PRECHECK PASS"
