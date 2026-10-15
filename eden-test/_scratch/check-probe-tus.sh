#!/bin/bash
# Syntax-check the two source files edited on 2026-10-05, in isolation, before
# paying for a full relink.  A relink is minutes; a macro or printf-format mistake
# found here costs seconds.
#
# This exists because link-trace.sh compiles 5 probe TUs + main + host table and
# then links a 126 MB NRO, and because a failed compile there leaves the previous
# .o in place -- which is exactly how an edit silently fails to reach the SD card.
#
# The INC string below is copied verbatim from ladder/link-trace.sh:236-251.  If
# that file changes, this one must change with it; the grep at the bottom prints
# both so a drift is visible.
set -u
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export PATH="$DEVKITPRO/devkitA64/bin:$PATH"
GEN=/work/.local/pinyon-shift/.local/generated
SDK=/work/.local/pinyon-shift/.local/rexglue
SL=/work/projects/nro-slimming
TMP=/tmp/tu-check
rm -rf "$TMP"; mkdir -p "$TMP"

INC="-D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -DREXGLUE_BUILD_CONFIG=\"Release\"
 -DFH1_GAME_ROOT=\"sdmc:/switch/fh1\" -DFH1_HOSTPTR_SCAN=1 -DFH1_HANDLE_CENSUS=1
 -DFH1_WAITER_SEARCH=1 -DFH1_GUEST_GAP=1 -DFH1_CALL_CENSUS=1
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

RC=0
check() {
  local src="$1" out="$2"
  printf '=== %s ===\n' "$(basename "$src")"
  if aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -fdata-sections -ffunction-sections \
       -c "$src" $INC -o "$TMP/$out" 2>"$TMP/$out.err"; then
    printf '  OK  %s B   err=%s B\n' "$(stat -c%s "$TMP/$out")" "$(wc -c < "$TMP/$out.err")"
    # -w suppresses warnings, so an empty .err is the expected state, not evidence
    # of a clean compile.  Surface anything that slipped through anyway.
    if [ -s "$TMP/$out.err" ]; then
      printf '  (stderr was not empty despite -w:)\n'
      head -5 "$TMP/$out.err" | sed 's/^/    /'
    fi
  else
    printf '  FAILED\n'
    grep -m8 'error:' "$TMP/$out.err" | sed 's/^/    /'
    RC=1
  fi
}

# fh1_guest_gap_probe.cpp -- the SELFCHECK verdict rewrite (three thresholds)
check "$SL/src/fh1_guest_gap_probe.cpp" guest_gap.o
# fh1_switch_main_extdata.cpp -- untouched this round, but it is the other TU the
# 0W section quotes, so a broken main.o would invalidate the next relink too
check "$SL/src/fh1_switch_main_extdata.cpp" main.o

# fh1_waiter_search.cpp -- the RING2 spin-flag dump added this round.
# Added explicitly because a "TU CHECK PASS" that never compiled the file I
# just edited is the same non-sequitur as a criterion reading the wrong log.
check "$SL/src/fh1_waiter_search.cpp" waiter.o
echo ""
echo "=== the RING2 spin-flag dump is really in waiter.o ==="
for s in 'SPIN-FLAG' 'RING-COUNT' 'RING2 pass='; do
  if aarch64-none-elf-strings "$TMP/waiter.o" | grep -qF "$s"; then
    echo "  present: \"$s\""
  else
    echo "  *** ABSENT: \"$s\" ***"
    RC=1
  fi
done

echo ""
echo "=== the new thresholds are actually in the object ==="
if aarch64-none-elf-strings "$TMP/guest_gap.o" 2>/dev/null | grep -q 'below the absolute floor of'; then
  echo "  new SELFCHECK text present -- the edit reached the compiled object"
else
  echo "  *** ABSENT: the SELFCHECK rewrite did NOT reach the object ***"
  RC=1
fi
if aarch64-none-elf-strings "$TMP/guest_gap.o" 2>/dev/null | grep -q 'is below the absolute floor of'; then
  :
else
  echo "  (note: the INCONCLUSIVE small-n branch text was not found either)"
fi

echo ""
echo "=== the facade-registration fix is really in main.o ==="
# The object size did not change between two quite different revisions of
# EnsureFacadeModuleRanges, so size proves nothing.  Check the call instead: an
# undefined symbol named RegisterModule can only come from source that calls it.
MISSING=0
for sym in RegisterModule InitializeFunctionTable; do
  if aarch64-none-elf-nm -u "$TMP/main.o" 2>/dev/null | grep -q "$sym"; then
    echo "  undefined ref '$sym' present -- the call exists in the object"
  else
    echo "  *** '$sym' NOT referenced: the edit did not reach the object ***"
    MISSING=1
  fi
done
for s in 'module range registered' 'InitializeFunctionTable refused' 'functions registered'; do
  if aarch64-none-elf-strings "$TMP/main.o" 2>/dev/null | grep -q "$s"; then
    echo "  string present: \"$s\""
  else
    echo "  *** string absent: \"$s\" ***"
    MISSING=1
  fi
done

echo ""
echo "=== confirm this INC still matches link-trace.sh ==="
grep -c 'FH1_GUEST_GAP=1' "$GEN/ladder/link-trace.sh" | sed 's/^/  FH1_GUEST_GAP=1 occurrences in link-trace.sh: /'

echo ""
if [ "$RC" -eq 0 ] && [ "$MISSING" -eq 0 ]; then echo "TU CHECK PASS"; else echo "TU CHECK FAIL"; exit 1; fi
exit "$RC"
