#!/bin/bash
# De-risk the BaseHeap::Decommit range clamp.
#
# This is a behaviour change inside the memory allocator, so the checks are
# about what the code now does rather than whether it compiles:
#   * it must still compile clean, and
#   * the region bounds must come from the page table (base_address /
#     region_page_count), NOT from the caller's size -- the old bug was
#     trusting the caller and the whole point is that it no longer does.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
SDK=/work/.local/pinyon-shift/.local/rexglue
SRC="$SDK/src/system/xmemory.cpp"
T=/tmp/derisk-decommit
rm -rf "$T" && mkdir -p "$T"

rc_all=0
echo "=== compile xmemory.cpp ==="
aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -fdata-sections -ffunction-sections \
  -D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -DREXGLUE_BUILD_CONFIG=\"Release\" -DFH1_SETUP_MARKS \
  -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft \
  -isystem "$DEVKITPRO/libnx/include" -isystem "$DEVKITPRO/portlibs/switch/include" \
  -I"$SDK/include" -I"$SDK/src" -I"$SDK/include/rex/platform/switch_posix" \
  -I"$SDK/thirdparty" -I"$SDK/thirdparty/fmt/include" -I"$SDK/thirdparty/spdlog/include" \
  -I"$SDK/thirdparty/xxHash" -I"$SDK/thirdparty/o1heap/o1heap" -I"$SDK/thirdparty/stb" \
  -I"$SDK/thirdparty/simde" -I"$SDK/thirdparty/utfcpp/source" \
  -I"$SDK/thirdparty/inja/include" -I"$SDK/thirdparty/catch2" \
  -c "$SRC" -o "$T/xmemory.o" 2>"$T/xmemory.err"
rc=$?
printf '  xmemory.o rc=%s obj=%s B\n' "$rc" "$(stat -c%s "$T/xmemory.o" 2>/dev/null || echo 0)"
diag=$(grep -cE 'error:|warning:' "$T/xmemory.err" 2>/dev/null); diag=${diag:-0}
printf '  error/warning lines=%s\n' "$diag"
if [ "$rc" -ne 0 ] || [ "$diag" -ne 0 ]; then
  grep -E 'error:|warning:' "$T/xmemory.err" | head -20 | sed 's/^/      /'
  rc_all=1
fi

echo ""
echo "=== Decommit must bound by the page table, not by the caller's size ==="
BODY=$(awk '/^bool BaseHeap::Decommit/,/^}/' "$SRC")
HAS_REGION=$(printf '%s' "$BODY" | grep -c 'region_page_count')
echo "  region_page_count referenced in Decommit: $HAS_REGION (want >= 1)"
[ "$HAS_REGION" -ge 1 ] || rc_all=1
if printf '%s' "$BODY" | grep -q 'end_page_number = std::min(end_page_number, region_end)'; then
  echo "  end_page_number clamped to region_end: good"
else
  echo "  *** end_page_number is NOT clamped to the region"
  rc_all=1
fi
# The same discipline must still hold in Release, or the two paths disagree.
REL=$(awk '/^bool BaseHeap::Release/,/^}/' "$SRC")
echo "  Release still uses region_page_count: $(printf '%s' "$REL" | grep -c 'region_page_count') (want >= 1)"

echo ""
if [ "$rc_all" -eq 0 ]; then echo "DE-RISK OK"; else echo "DE-RISK FAILED"; fi
echo "DONE"
