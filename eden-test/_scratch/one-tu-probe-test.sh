#!/bin/bash
# Compile exactly ONE guest TU with the exact flags build-all-aarch64.sh uses.
# A full rebuild is 9 minutes; a macro mistake discovered there is expensive.
# The previous attempt failed with
#     pinyon_shift_pch.h:104:3: error: expected primary-expression before 'do'
# because FH1_SWEEP was a `do{}while(0)` statement used as a comma operand.
# This is here so the next mistake costs seconds.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$PATH"
GEN=/work/.local/pinyon-shift/.local/generated/default
SDK=/work/.local/pinyon-shift/.local/rexglue
TMP=/tmp/one-tu
rm -rf "$TMP"; mkdir -p "$TMP"

INC="-D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft
 -DFH1_CALL_CENSUS=1
 -I$GEN -I$SDK/include
 -I$SDK/thirdparty/fmt/include -I$SDK/thirdparty/spdlog/include
 -I$SDK/thirdparty/xxHash -I$SDK/thirdparty/o1heap -I$SDK/thirdparty/stb
 -I$SDK/thirdparty/simde -I$SDK/thirdparty/utfcpp -I$SDK/thirdparty/inja/include"

cd "$GEN" || exit 1
for u in pinyon_shift_recomp.0.cpp pinyon_shift_recomp.109.cpp pinyon_shift_recomp.223.cpp; do
  echo "=== $u ==="
  if aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -c "$u" $INC -o "$TMP/${u%.cpp}.o" 2>"$TMP/${u%.cpp}.err"; then
    echo "  OK  $(stat -c%s "$TMP/${u%.cpp}.o") B  err=$(wc -c < "$TMP/${u%.cpp}.err") B"
  else
    echo "  FAILED"
    grep -m5 'error:' "$TMP/${u%.cpp}.err" | sed 's/^/    /'
    exit 1
  fi
done

echo ""
echo "=== does the probe actually fire? grep the object for the symbol + string ==="
aarch64-none-elf-nm "$TMP/pinyon_shift_recomp.0.o" | grep -i 'fh1_sweep_probe' | sed 's/^/  /'
echo "  (an undefined 'U fh1_sweep_probe' here is CORRECT: the guest TU calls it,"
echo "   the definition lives in the main TU, which is the other link input)"
echo ""
echo "=== confirm the string made it into .rodata ==="
if aarch64-none-elf-strings "$TMP/pinyon_shift_recomp.0.o" | grep -q 'window=30000000-30FFFFFF'; then
  echo "  probe format string present in the object -- the macro reached the code"
else
  echo "  WARNING: format string absent; check the macro is actually expanded"
fi
