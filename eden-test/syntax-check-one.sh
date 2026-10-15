#!/bin/bash
# Single-TU syntax check for one file, using the exact flags link-trace.sh uses.
#
# Why this exists: the full build is 26 TUs and ~45 minutes with no incremental
# path, so a one-line typo costs 45 minutes to find out about. This compiles
# exactly one translation unit in a few seconds, with the same compiler, the
# same INC set and the same -w, so "it compiles here" means "it compiles there"
# for everything except the final link.
#
# Usage:  bash /work/eden-test/syntax-check-one.sh <abs-path-to-.cpp> [extra -D...]
set -u

export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"

GEN=/work/.local/pinyon-shift/.local/generated
SDK=/work/.local/pinyon-shift/.local/rexglue
OUT=/work/out/fh1-trace
SL=/work/projects/nro-slimming
mkdir -p "$OUT"

SRC="${1:?usage: syntax-check-one.sh <file.cpp> [extra defines]}"
shift || true

# -DFH1_SETUP_MARKS because link-trace.sh passes it (SDK_INC, near its top) and
# without it runtime.cpp fails on SETUP_TRACEF, which looks like a broken edit
# rather than a missing macro. Match the real build. Keep this comment OUTSIDE
# the quoted string: a '#' inside double quotes is not a comment to the shell, it
# just becomes arguments, and the compiler then reports "multiple files".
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

# The feature macros link-trace.sh actually passes (line 238).  Without this line
# every probe is compiled OUT: in fh1_switch_main_extdata.cpp the whole
# `#if FH1_CALL_CENSUS` block (lines 294-1446, the STRPROBE) vanishes, so an edit
# inside it is "verified" without ever being parsed.  That is how a
# precision error in fh1_str_probe() passed here and failed the real link build.
FEATURE_DEFS="-DFH1_WAITER_SEARCH=1 -DFH1_GUEST_GAP=1 -DFH1_CALL_CENSUS=1"

base=$(basename "$SRC" .cpp)

# -w matches the real build. Run again without it to see warnings, but a clean
# rc here is the acceptance signal, not a warning-free run.
aarch64-none-elf-g++ -std=gnu++23 -O2 -Wall -Wextra -fPIC -fdata-sections -ffunction-sections \
  -c "$SRC" $INC $FEATURE_DEFS "$@" \
  -o "$OUT/syntaxcheck-$base.o" 2>"$OUT/syntaxcheck-$base.err"
rc=$?

n=$(stat -c%s "$OUT/syntaxcheck-$base.err" 2>/dev/null || echo 0)
echo "=== $(basename "$SRC") : rc=$rc  diagnostics=$n B ==="
if [ "$n" -gt 0 ]; then
  head -60 "$OUT/syntaxcheck-$base.err" | sed 's/^/  /'
fi
if [ "$rc" -eq 0 ]; then
  echo "  object: $(stat -c%s "$OUT/syntaxcheck-$base.o") B"
fi
exit $rc
