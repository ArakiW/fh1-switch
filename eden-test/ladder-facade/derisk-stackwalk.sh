#!/bin/bash
# De-risk the title's guest stack walker (fh1_switch_main_extdata.cpp).
#
# It is not an SDK TU, so derisk-batch.sh does not cover it, and it dereferences
# guest memory the heartbeat has no business touching. Two things must hold:
#   * it compiles clean, and
#   * the "STACK" marker and the code-range filter survive into .rodata, so the
#     output is findable in the crash log.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
SDK=/work/.local/pinyon-shift/.local/rexglue
TITLE=/work/projects/nro-slimming/src/fh1_switch_main_extdata.cpp
T=/tmp/derisk-stack
rm -rf "$T" && mkdir -p "$T"

SDKINC="-isystem $DEVKITPRO/libnx/include -isystem $DEVKITPRO/portlibs/switch/include
 -I$SDK/include -I$SDK/src -I$SDK/include/rex/platform/switch_posix
 -I/work/projects/nro-slimming/src
 -I/work/.local/pinyon-shift/.local/generated/default
 -I$SDK/thirdparty -I$SDK/thirdparty/fmt/include
 -I$SDK/thirdparty/spdlog/include -I$SDK/thirdparty/xxHash
 -I$SDK/thirdparty/o1heap/o1heap -I$SDK/thirdparty/stb
 -I$SDK/thirdparty/simde -I$SDK/thirdparty/utfcpp/source
 -I$SDK/thirdparty/inja/include -I$SDK/thirdparty/catch2
 -I$SDK/thirdparty/imgui -I$SDK/thirdparty/sdl3/include"

rc_all=0
echo "=== compile the title TU ==="
aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -fdata-sections -ffunction-sections \
  -D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -DREXGLUE_BUILD_CONFIG=\"Release\" \
  -DFH1_SETUP_MARKS \
  -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft \
  $SDKINC -c "$TITLE" -o "$T/main_probe.o" 2>"$T/main_probe.err"
rc=$?
printf '  main_probe.o rc=%s obj=%s B\n' "$rc" "$(stat -c%s "$T/main_probe.o" 2>/dev/null || echo 0)"
diag=$(grep -cE 'error:|warning:' "$T/main_probe.err" 2>/dev/null); diag=${diag:-0}
printf '  error/warning lines=%s\n' "$diag"
if [ "$rc" -ne 0 ] || [ "$diag" -ne 0 ]; then
  grep -E 'error:|warning:' "$T/main_probe.err" | head -20 | sed 's/^/      /'
  rc_all=1
fi

echo ""
echo "=== the walker must still be recognisable in the output ==="
for pat in 'STACK %s sp=' 'THREADS (%s)'; do
  n=$(aarch64-none-elf-strings "$T/main_probe.o" 2>/dev/null | grep -c -- "$pat")
  printf '  %-28s %s hit(s)\n' "$pat" "$n"
  [ "${n:-0}" -ge 1 ] || rc_all=1
done

echo ""
if [ "$rc_all" -eq 0 ]; then echo "DE-RISK OK"; else echo "DE-RISK FAILED"; fi
echo "DONE"
