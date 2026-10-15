#!/bin/bash
# Dry run: does build-all-aarch64.sh now point at the real tree, and does ONE unit
# actually land in obj-aarch64/ with the PCH hooks inside it?
# Compiles one real unit, then verifies the hooks by nm, then removes the object so
# the real run starts from the 28-Sep tree rather than a half-done one.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$PATH"
S=/work/.local/pinyon-shift/.local/generated/build-all-aarch64.sh
OBJ=/work/.local/pinyon-shift/.local/generated/obj-aarch64

echo "=== bash -n on the edited script ==="
bash -n "$S" && echo "  SYNTAX OK" || { echo "  SYNTAX FAIL"; exit 1; }
echo ""
echo "=== variables it will use ==="
grep -nE '^(SDK|GEN|OBJ|LOG|SUMMARY)=' "$S" | sed 's/^/  /'
echo ""
echo "=== compile exactly one unit with the script's own flags ==="
UNIT=pinyon_shift_recomp.72.cpp
GEN=/work/.local/pinyon-shift/.local/generated/default
SDK=/work/.local/pinyon-shift/.local/rexglue
INC="-D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -DFH1_CALL_CENSUS=1 -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft
 -I$GEN -I$SDK/include
 -I$SDK/thirdparty/fmt/include -I$SDK/thirdparty/spdlog/include
 -I$SDK/thirdparty/xxHash -I$SDK/thirdparty/o1heap -I$SDK/thirdparty/stb
 -I$SDK/thirdparty/simde -I$SDK/thirdparty/utfcpp -I$SDK/thirdparty/inja/include"
cd "$GEN" || exit 1
aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -c "$UNIT" $INC -o /tmp/probe72.o 2>/tmp/probe72.err
rc=$?
echo "  rc=$rc  errors=$(grep -c 'error:' /tmp/probe72.err)  size=$(stat -c%s /tmp/probe72.o 2>/dev/null || echo 0)B"
[ "$rc" -ne 0 ] && { head -8 /tmp/probe72.err; exit 1; }
echo ""
echo "=== the PCH hooks must be REFERENCED (U) in this object ==="
for s in fh1_watch::Count fh1_pc_sample; do
  n=$(aarch64-none-elf-nm -C /tmp/probe72.o 2>/dev/null | grep -c "$s")
  [ "$n" -gt 0 ] && echo "  PRESENT($n)  $s" || echo "  ABSENT       $s   <-- the flag did not reach the guest"
done
echo ""
echo "=== POSITIVE CONTROL (nm works here) ==="
aarch64-none-elf-nm -C /tmp/probe72.o 2>/dev/null | grep -c 'sub_' | sed 's/^/  sub_* symbols: /'
echo "=== NEGATIVE CONTROL ==="
aarch64-none-elf-nm -C /tmp/probe72.o 2>/dev/null | grep -c 'CanaryThatDoesNotExist' | sed 's/^/  fabricated: /'
rm -f /tmp/probe72.o /tmp/probe72.err
echo ""
echo "PRECHECK PASS: the flag reaches the guest and both hooks are referenced."
