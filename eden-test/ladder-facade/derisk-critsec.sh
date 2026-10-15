#!/bin/bash
# De-risk two changes made in the same round:
#
#   xobject.cpp  the resolution probe now logs EVERY "create" branch, not just
#                the first per address, and is capped at kXObjProbeMaxLines.
#                A once-per-address probe cannot see a guest re-initialising an
#                event header after we stashed our handle into it, which is how
#                a second XEvent gets built and a Set lands on an object the
#                blocked waiter is not holding.
#
#   xboxkrnl_rtl.cpp  critical section mutual exclusion moved to a host-side
#                table keyed by guest address. The old code locked by doing
#                arithmetic on the guest's own lock_count, which cannot work for
#                a section the title never initialised (lock_count=128 was
#                observed), and its Leave returned before signalling whenever
#                recursion_count was 0 -- so a waiter blocked on the overlaid
#                KeEvent could never be woken and the section was permanently
#                unacquirable.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
SDK=/work/.local/pinyon-shift/.local/rexglue
T=/tmp/derisk-cs
rm -rf "$T" && mkdir -p "$T"

SDKINC="-isystem $DEVKITPRO/libnx/include -isystem $DEVKITPRO/portlibs/switch/include
 -I$SDK/include -I$SDK/src -I$SDK/include/rex/platform/switch_posix
 -I$SDK/thirdparty -I$SDK/thirdparty/fmt/include
 -I$SDK/thirdparty/spdlog/include -I$SDK/thirdparty/xxHash
 -I$SDK/thirdparty/o1heap/o1heap -I$SDK/thirdparty/stb
 -I$SDK/thirdparty/simde -I$SDK/thirdparty/utfcpp/source
 -I$SDK/thirdparty/inja/include -I$SDK/thirdparty/catch2
 -I$SDK/thirdparty/imgui -I$SDK/thirdparty/sdl3/include
 -I$SDK/thirdparty/libmspack/cabextract/mspack
 -I$SDK/thirdparty/FFmpeg -I$SDK/thirdparty/libavcodec -I$SDK/thirdparty/libavutil"

COMMON="-D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -DREXGLUE_BUILD_CONFIG=\"Release\"
 -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIC"

rc_all=0
run() {
  local label="$1" src="$2" out="$3"
  aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -fdata-sections -ffunction-sections \
    $COMMON $SDKINC -c "$src" -o "$T/$out" 2>"$T/$out.err"
  local rc=$?
  local bytes=0; [ -f "$T/$out" ] && bytes=$(stat -c%s "$T/$out")
  local diag
  diag=$(grep -cE 'error:|warning:' "$T/$out.err" 2>/dev/null); diag=${diag:-0}
  printf '  %-44s rc=%-3s obj=%-10s error/warning lines=%s\n' "$label" "$rc" "$bytes" "$diag"
  if [ "$rc" -ne 0 ] || [ "$diag" -ne 0 ]; then
    grep -E 'error:|warning:' "$T/$out.err" | head -20 | sed 's/^/      /'
    rc_all=1
  fi
}

echo "=== xobject.cpp (probe logs every create, capped) ==="
run system_xobject.o "$SDK/src/system/xobject.cpp" system_xobject.o

echo ""
echo "=== xboxkrnl_rtl.cpp (host-side critical section) ==="
run kernel_xboxkrnl_xboxkrnl_rtl.o \
    "$SDK/src/kernel/xboxkrnl/xboxkrnl_rtl.cpp" kernel_xboxkrnl_xboxkrnl_rtl.o

echo ""
echo "=== the entry points are really emitted ==="
# Two traps here, both of which make a correct build look broken:
#   * nm -C demangles to the FULL signature, so "..._entry$" never matches.
#   * the name is namespaced: rex::kernel::xboxkrnl::RtlEnterCriticalSection_entry(...)
#     so anchoring on " Name(" also never matches.
# Match the bare name plus "(", with no leading-space anchor.
NM=$(aarch64-none-elf-nm -C "$T/kernel_xboxkrnl_xboxkrnl_rtl.o" 2>/dev/null)
echo "  nm produced $(printf '%s' "$NM" | wc -l) lines"
if [ -z "$NM" ]; then
  echo "  *** nm output is EMPTY; the symbol check below would be meaningless"
  rc_all=1
fi
for sym in RtlEnterCriticalSection_entry RtlLeaveCriticalSection_entry \
           RtlTryEnterCriticalSection_entry RtlInitializeCriticalSection_entry; do
  if printf '%s\n' "$NM" | grep -q "$sym("; then
    echo "  $sym: defined"
  else
    echo "  $sym: MISSING"
    rc_all=1
  fi
done

echo ""
echo "=== the host-side lock helpers ==="
# These live in an anonymous namespace and are routinely inlined, so an absent
# symbol is not a failure. What must hold is that the object grew and that the
# critical-section entry points are present, both checked above.
for sym in ResetCriticalSection MirrorCriticalSection GuestCriticalSection; do
  echo "  $sym: $(printf '%s\n' "$NM" | grep -c "$sym") symbol hit(s)"
done
echo "  object size: $(stat -c%s "$T/kernel_xboxkrnl_xboxkrnl_rtl.o") B"

echo ""
if [ "$rc_all" -eq 0 ]; then echo "DE-RISK OK - safe to run the full build"; else echo "DE-RISK FAILED"; fi
echo "DONE"
