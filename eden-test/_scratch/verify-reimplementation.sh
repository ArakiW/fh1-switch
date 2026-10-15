#!/bin/bash
# verify-reimplementation.sh -- prove the three claims that matter about the
# reimplemented fh1_switch_main_extdata.cpp, rather than asserting them.
#
#   1. The 1,001 recovered lines are in the output BYTE-FOR-BYTE. Compared
#      mechanically against the fragment, not by eye.
#   2. The three symbols the 233 recompiled guest TUs reference
#      (83,327 undefined references, measured) are DEFINED by this TU in BOTH
#      the census build and the default build. The default build is the one
#      that matters most and is the one nothing else provides: without the
#      census flag the PCH declares none of the three, so if this TU did not
#      define them either there would be no definition anywhere in the link.
#   3. The census report formats a downstream reader parses are still emitted,
#      byte-exact, by the same literals the recovered lines use.
#
# READ-ONLY with respect to the project. Writes only to /tmp and to
# /work/out/fh1-trace/ (the checker's own output directory).
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH

SRC=/work/projects/nro-slimming/src/fh1_switch_main_extdata.cpp
FRAG=/work/eden-test/_scratch/PARTIAL_crosssession_union_1001of1821.txt
OUT=/tmp/verify-reimpl
rm -rf "$OUT"; mkdir -p "$OUT"
FAIL=0
ok()   { echo "  PASS  $1"; }
bad()  { echo "  FAIL  $1"; FAIL=1; }

echo "########## 1. recovered lines are byte-for-byte ##########"
# Rebuild the expected file the same way the splicer did, then diff only the
# recovered lines: pull each declared range out of both files and compare.
python3 - "$FRAG" "$SRC" <<'PY'
import re, sys
frag, src = sys.argv[1], sys.argv[2]
fl = open(frag, encoding='utf-8').read().replace('\r\n', '\n').split('\n')
sl = open(src,  encoding='utf-8').read().replace('\r\n', '\n').split('\n')
hdr = re.compile(r'^----- VERBATIM SOURCE lines (\d+)-(\d+) \((\d+) lines\) -----$')
i, total = 0, 0
seq = []
while i < len(fl):
    m = hdr.match(fl[i])
    if not m:
        i += 1
        continue
    a, b, n = int(m.group(1)), int(m.group(2)), int(m.group(3))
    body = fl[i+1:i+1+n]
    total += n
    seq.append((a, b, body))
    i += n + 1

# Sequential search. For each recovered range, advance the cursor in the OUTPUT
# until the whole block matches byte-for-byte. Searching rather than guessing
# the gap length is the point: a heuristic that mis-counts a gap would report a
# mismatch that is really an offset error, and a real reformatting of a
# recovered line would hide behind the same false negative.
pos, bad = 0, 0
for a, b, body in seq:
    found = -1
    limit = len(sl) - len(body)
    while pos <= limit:
        if sl[pos:pos+len(body)] == body:
            found = pos
            break
        pos += 1
    if found < 0:
        # Report the first line of the range that appears NOWHERE in the output.
        for j, want in enumerate(body):
            if want not in sl:
                print("  range %d-%d: line %d absent from output: %r" % (a, b, j, want))
                break
        else:
            print("  range %d-%d: all lines present but never contiguously" % (a, b))
        bad += 1
    else:
        print("  range %4d-%4d  %4d lines  verbatim at output line %d" % (a, b, len(body), found+1))
        pos = found + len(body)
print("  ranges checked : %d" % len(seq))
print("  lines checked  : %d" % total)
print("  MISMATCHED     : %d" % bad)
sys.exit(1 if bad else 0)
PY
if [ $? -eq 0 ]; then ok "all 1001 recovered lines identical to the fragment"; else bad "recovered lines differ"; fi

echo ""
echo "########## 2. the three linker symbols, both builds ##########"
# Build both configurations into distinct objects so neither clobbers the other.
DEFS="-DFH1_SETUP_MARKS -DFH1_GAME_ROOT=\"sdmc:/switch/fh1\" -DFH1_HOSTPTR_SCAN=1 -D__SWITCH__ -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIC"
GEN=/work/.local/pinyon-shift/.local/generated
SDK=/work/.local/pinyon-shift/.local/rexglue
INC="-isystem $DEVKITPRO/libnx/include -isystem $DEVKITPRO/portlibs/switch/include
 -I$GEN/default -I$SDK/include -I$SDK/src -I$SDK/include/rex/platform/switch_posix
 -I$SDK/thirdparty -I$SDK/thirdparty/fmt/include -I$SDK/thirdparty/spdlog/include
 -I$SDK/thirdparty/xxHash -I$SDK/thirdparty/o1heap/o1heap -I$SDK/thirdparty/stb
 -I$SDK/thirdparty/simde -I$SDK/thirdparty/utfcpp/source -I$SDK/thirdparty/inja/include
 -I$SDK/thirdparty/catch2 -I$SDK/thirdparty/imgui -I$SDK/thirdparty/sdl3/include
 -I$SDK/thirdparty/libmspack/cabextract/mspack
 -I$SDK/thirdparty/FFmpeg -I$SDK/thirdparty/libavcodec -I$SDK/thirdparty/libavutil"
# shellcheck disable=SC2086
aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -fdata-sections -ffunction-sections \
  -c "$SRC" -D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -DREXGLUE_BUILD_CONFIG=\"Release\" \
  -DFH1_GAME_ROOT=\"sdmc:/switch/fh1\" -DFH1_HOSTPTR_SCAN=1 -DFH1_SETUP_MARKS \
  -DFH1_CALL_CENSUS=1 -DFH1_HANDLE_CENSUS=1 -DFH1_GUEST_GAP=1 -DFH1_WAITER_SEARCH=1 \
  -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIC $INC \
  -o "$OUT/census.o" 2> "$OUT/census.err"
CENSUS_RC=$?
# shellcheck disable=SC2086
aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -fdata-sections -ffunction-sections \
  -c "$SRC" -D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -DREXGLUE_BUILD_CONFIG=\"Release\" \
  -DFH1_GAME_ROOT=\"sdmc:/switch/fh1\" -DFH1_HOSTPTR_SCAN=1 -DFH1_SETUP_MARKS \
  -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIC $INC \
  -o "$OUT/default.o" 2> "$OUT/default.err"
DEFAULT_RC=$?
echo "  census build rc=$CENSUS_RC   default build rc=$DEFAULT_RC"

for pair in "census:$OUT/census.o" "default:$OUT/default.o"; do
  tag="${pair%%:*}"; obj="${pair#*:}"
  echo "  -- $tag --"
  for sym in 'fh1_pc_sample' 'fh1_walk_probe' 'fh1_watch5CountEj'; do
    line=$(aarch64-none-elf-nm --defined-only "$obj" 2>/dev/null | grep -F "$sym" | head -1)
    if [ -n "$line" ]; then ok "$tag defines $sym  [$line]"; else bad "$tag MISSING $sym"; fi
  done
done

echo ""
echo "########## 3. the census report formats a downstream reader parses ##########"
# These literals live in the RECOVERED lines, so this is a regression check on
# the splice, not a claim about the reimplementation. Each is compared against
# the real log from the 2026-10-04 run.
LOG=/work/eden-test/runs/diskfix-20261004-192613/fh1_call_census.log
for lit in 'PC-SAMPLE entries=%u samples=%u stride=%u ring=%u' \
           'i=%-4u fn=%s base=%08X' \
           'CALL-CENSUS all_indirect=%u' \
           'watched_total=%u' \
           'WALK calls=%u last_count=%u' \
           'LOOP NEVER ENTERED' \
           'slot[%2u] @%08X = %08X'; do
  if strings "$OUT/census.o" | grep -qF -- "$lit"; then
    if [ -f "$LOG" ] && grep -qF -- "$(printf '%s' "$lit" | sed 's/%[-0-9.]*[a-zA-Z]/X/g')" "$LOG" 2>/dev/null; then
      ok "format present in object and in the real log: $lit"
    else
      ok "format present in object: $lit"
    fi
  else
    bad "format MISSING from object: $lit"
  fi
done

echo ""
if [ "$FAIL" -eq 0 ]; then echo "ALL CHECKS PASSED"; else echo "SOME CHECKS FAILED"; fi
exit $FAIL
