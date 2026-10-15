#!/bin/bash
# Quick de-risk: compile ONLY the three new link inputs, standalone.
# The full build takes ~30 min; if module_registry.cpp or a facade host table
# has a compile error there is no reason to find that out 25 minutes in.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
GEN=/work/.local/pinyon-shift/.local/generated
SDK=/work/.local/pinyon-shift/.local/rexglue
SL=/work/projects/nro-slimming
T=/tmp/derisk
rm -rf "$T" && mkdir -p "$T"

INC="-D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -DREXGLUE_BUILD_CONFIG=\"Release\"
 -DFH1_GAME_ROOT=\"sdmc:/switch/fh1\"
 -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIC
 -isystem $DEVKITPRO/libnx/include -isystem $DEVKITPRO/portlibs/switch/include
 -I$GEN/default -I$SDK/include -I$SDK/src
 -I$SDK/include/rex/platform/switch_posix
 -I$SDK/thirdparty -I$SDK/thirdparty/fmt/include
 -I$SDK/thirdparty/spdlog/include -I$SDK/thirdparty/xxHash
 -I$SDK/thirdparty/o1heap/o1heap -I$SDK/thirdparty/stb
 -I$SDK/thirdparty/simde -I$SDK/thirdparty/utfcpp/source"

echo "=== [1] module_registry.cpp ==="
aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -fdata-sections -ffunction-sections \
  -c "$GEN/default/module_registry.cpp" $INC -o "$T/module_registry.o" 2>"$T/mr.err"
echo "  rc=$?  err_bytes=$(stat -c%s "$T/mr.err")"
head -20 "$T/mr.err" | sed 's/^/    /'
[ -f "$T/module_registry.o" ] && echo "  defined: $(aarch64-none-elf-nm --defined-only "$T/module_registry.o" 2>/dev/null | grep -c RegisterRecompiledModules) RegisterRecompiledModules"

echo ""
echo "=== [2] facade host tables (each with its own pch on the include path) ==="
FACC="-isystem $DEVKITPRO/libnx/include -isystem $DEVKITPRO/portlibs/switch/include
 -I$SDK/include -I$SDK/src
 -I$SDK/thirdparty/fmt/include -I$SDK/thirdparty/spdlog/include
 -I$SDK/thirdparty/xxHash -I$SDK/thirdparty/o1heap/o1heap
 -I$SDK/thirdparty/stb -I$SDK/thirdparty/simde -I$SDK/thirdparty/utfcpp/source"
for m in xmedia speech; do
  aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -fdata-sections -ffunction-sections \
    -D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET \
    -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft \
    -I"$GEN/$m" $FACC \
    -c "$SL/stage/kHostTable_$m.cpp" -o "$T/kHostTable_$m.o" 2>"$T/kt_$m.err"
  echo "  [$m] rc=$?  err_bytes=$(stat -c%s "$T/kt_$m.err")  obj=$(stat -c%s "$T/kHostTable_$m.o" 2>/dev/null || echo 0)"
  head -12 "$T/kt_$m.err" | sed 's/^/      /'
  aarch64-none-elf-nm --defined-only "$T/kHostTable_$m.o" 2>/dev/null \
    | grep -E 'kHostTable' | sed 's/^/      /'
done

echo ""
echo "=== [3] does the title source still parse (syntax only, no codegen)? ==="
aarch64-none-elf-g++ -std=gnu++23 -fsyntax-only -fPIC \
  -D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -DREXGLUE_BUILD_CONFIG=\"Release\" \
  -DFH1_GAME_ROOT=\"sdmc:/switch/fh1\" \
  -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft \
  -isystem $DEVKITPRO/libnx/include -isystem $DEVKITPRO/portlibs/switch/include \
  -I$GEN/default -I$SDK/include -I$SDK/src \
  -I$SDK/include/rex/platform/switch_posix \
  -I$SDK/thirdparty -I$SDK/thirdparty/fmt/include \
  -I$SDK/thirdparty/spdlog/include -I$SDK/thirdparty/xxHash \
  -I$SDK/thirdparty/o1heap/o1heap -I$SDK/thirdparty/stb \
  -I$SDK/thirdparty/simde -I$SDK/thirdparty/utfcpp/source \
  -I$SDK/thirdparty/imgui -I$SDK/thirdparty/sdl3/include \
  -I$SL/src \
  "$SL/src/fh1_switch_main_extdata.cpp" 2>"$T/main.err"
echo "  syntax rc=$?  err_bytes=$(stat -c%s "$T/main.err")"
grep -E 'error' "$T/main.err" | head -20 | sed 's/^/    /'
echo "DONE"
