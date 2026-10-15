#!/bin/bash
# verify-census-symbols.sh -- prove that MACRO=0 contributes nothing to the build.
#
# The requirement is that a build with the macro off contains zero symbols from
# fh1_handle_census.cpp.  "The file compiles" is not that: with -ffunction-sections and
# -Wl,--gc-sections a symbol can exist and still be dropped at link time, or exist and
# cost space.  So this builds the same single TU twice, once per macro value, and
# compares the symbol tables directly.
#
# Kept as a file rather than an inline `docker run` because PowerShell rewrites pipes and
# < inside such a command line.
#
# Usage:  bash /work/eden-test/verify-census-symbols.sh [source.cpp] [MACRO] [symbol-regex]
# Exit:   0 only if the OFF build has zero census symbols and the ON build has some.
set -u

export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"

GEN=/work/.local/pinyon-shift/.local/generated
SDK=/work/.local/pinyon-shift/.local/rexglue
OUT=/work/out/fh1-trace
SL=/work/projects/nro-slimming
SRC="$SL/src/${1:-fh1_handle_census.cpp}"
MACRO="${2:-FH1_HANDLE_CENSUS}"
SYMRE="${3:-fh1_handle_census::}"
mkdir -p "$OUT"

INC="-D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -DREXGLUE_BUILD_CONFIG=\"Release\"
 -DFH1_GAME_ROOT=\"sdmc:/switch/fh1\" -DFH1_HOSTPTR_SCAN=1
 -DFH1_SETUP_MARKS
 -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIC
 -isystem $DEVKITPRO/libnx/include -isystem $DEVKITPRO/portlibs/switch/include
 -I$GEN/default -I$SDK/include -I$SDK/src
 -I$SDK/include/rex/platform/switch_posix
 -I$SDK/thirdparty -I$SDK/thirdparty/fmt/include
 -I$SDK/thirdparty/spdlog/include -I$SDK/thirdparty/xxHash
 -I$SDK/thirdparty/o1heap/o1heap -I$SDK/thirdparty/stb
 -I$SDK/thirdparty/simde -I$SDK/thirdparty/utfcpp/source
 -I$SDK/thirdparty/inja/include -I$SDK/thirdparty/catch2
 -I$SDK/thirdparty/imgui -I$SDK/thirdparty/sdl3/include
 -I$SDK/thirdparty/libmspack/cabextract/mspack
 -I$SDK/thirdparty/FFmpeg -I$SDK/thirdparty/libavcodec
 -I$SDK/thirdparty/libavutil"

build() {
  # $1 = macro value, $2 = output object
  aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -fdata-sections -ffunction-sections \
    -c "$SRC" $INC "-D$MACRO=$1" -o "$2" 2>"$2.err"
  return $?
}

# Census symbols.
census_syms() {
  aarch64-none-elf-nm -C "$1" 2>/dev/null \
    | grep -cE "$SYMRE"
}

# Instrument strings: the log/cfg paths, the line prefixes and the hook names.  The
# object file's OWN NAME ("fh1_handle_census.cpp") is deliberately excluded -- it is
# this file's name recorded in .strtab, present in every object the compiler makes from
# it, and says nothing about whether the probe is compiled in.  Counting it produced a
# false FAIL that had to be chased down before it could be dismissed.
census_strings() {
  # Instrument-observable strings ONLY. Do not match SYMRE here: that matches the
  # object's own filename in .strtab, which every object the compiler makes from
  # this file carries. Including it reproduced exactly the false positive the
  # comment above documents -- the OFF build reported 1 string and it was
  # "fh1_waiter_search.cpp". Match what the probe PRINTS, not its name.
  strings "$1" 2>/dev/null \
    | grep -cE 'sdmc:/fh1_|WAITER-SEARCH|HANDLE-CENSUS|fh1_handle_census_on_'
}

echo "=== OFF build (FH1_HANDLE_CENSUS=0) ==="
build 0 "$OUT/vsym-off.o"
echo "  compile rc=$?  object=$(stat -c%s "$OUT/vsym-off.o" 2>/dev/null || echo none) B"
off_syms=$(census_syms "$OUT/vsym-off.o")
off_strs=$(census_strings "$OUT/vsym-off.o")
echo "  census symbols: $off_syms"
echo "  census strings: $off_strs"
echo "  all symbols:"
aarch64-none-elf-nm -C "$OUT/vsym-off.o" 2>/dev/null | sed 's/^/    /' | head -20

echo ""
echo "=== ON build (FH1_HANDLE_CENSUS=1) ==="
build 1 "$OUT/vsym-on.o"
echo "  compile rc=$?  object=$(stat -c%s "$OUT/vsym-on.o" 2>/dev/null || echo none) B"
on_syms=$(census_syms "$OUT/vsym-on.o")
on_strs=$(census_strings "$OUT/vsym-on.o")
echo "  census symbols: $on_syms"
echo "  census strings: $on_strs"
aarch64-none-elf-nm -C "$OUT/vsym-on.o" 2>/dev/null | grep -E "$SYMRE" | sed 's/^/    /'

echo ""
echo "=== verdict ==="
rc=0
if [ "$off_syms" != "0" ]; then
  echo "  FAIL: macro-off build carries $off_syms census symbol(s)"
  rc=1
else
  echo "  PASS: macro-off build carries zero census symbols"
fi
if [ "$off_strs" != "0" ]; then
  echo "  FAIL: macro-off build carries $off_strs census string(s)"
  rc=1
else
  echo "  PASS: macro-off build carries zero census strings"
fi
if [ "$on_syms" = "0" ]; then
  echo "  FAIL: macro-on build carries no census symbols, so the census cannot fire"
  rc=1
else
  echo "  PASS: macro-on build carries $on_syms census symbols"
fi
echo "exit $rc"
exit $rc
