#!/bin/bash
# probe-xthread-link.sh -- why does a recompiled xthread.cpp lose
# XThread::Reenter / XThread::SelfSuspend / IsReentryTraceEnabled?
set -u
G=/work/.local/pinyon-shift/.local/generated
O=/work/out/fh1-trace
SDK=/work/.local/pinyon-shift/.local/rexglue

echo "=== prebuilt sdk-obj/system_xthread.o ==="
aarch64-none-elf-nm -C "$G/sdk-obj/system_xthread.o" 2>/dev/null | grep -E 'Reenter|SelfSuspend' | head -6

echo ""
echo "=== my recompiled system_xthread.o ==="
aarch64-none-elf-nm -C "$O/system_xthread.o" 2>/dev/null | grep -E 'Reenter|SelfSuspend' | head -6

echo ""
echo "=== which prebuilt objects define those symbols ==="
for o in "$G"/sdk-obj/*.o; do
  if aarch64-none-elf-nm "$o" 2>/dev/null | grep -qE ' (Reenter|IsReentryTraceEnabled)'; then
    echo "  $(basename "$o")"
  fi
done

echo ""
echo "=== how platform.h decides the platform macros ==="
grep -n 'REX_PLATFORM_SWITCH\|REX_PLATFORM_LINUX\|REX_PLATFORM_WIN32\|defined(__SWITCH__)\|__linux__' \
  "$SDK/include/rex/platform.h" | head -20

echo ""
echo "=== the guard blocks around SelfSuspend / Reenter in xthread.cpp ==="
sed -n '950,1015p' "$SDK/src/system/xthread.cpp" | grep -n '#if\|#else\|#endif\|Reenter\|SelfSuspend' | head -20
