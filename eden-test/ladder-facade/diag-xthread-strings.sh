#!/bin/bash
# Why did the XThread::Create step breadcrumbs not show up in .rodata?
# The existing XT KTHREAD / XT PCR markers from the same file DO print at
# runtime, so XT_TRACEF is not compiled out -- which means the question is
# whether the new strings are actually in this object or the check was wrong.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
SDK=/work/.local/pinyon-shift/.local/rexglue
T=/tmp/derisk-batch
O="$T/system_xthread.o"

echo "=== every XT string in the object ==="
aarch64-none-elf-strings "$O" 2>/dev/null | grep -n 'XT ' | head -40
echo ""

echo "=== does the source actually contain the new breadcrumbs? ==="
grep -n 'XT Create step=' "$SDK/src/system/xthread.cpp" | head -20
echo ""

echo "=== how is XT_TRACEF defined in this TU? ==="
grep -n 'XT_TRACEF' "$SDK/src/system/xthread.cpp" | head -3
echo "--- the macro definition ---"
grep -n -B2 -A8 'define XT_TRACEF' "$SDK/src/system/xthread.cpp" | head -30
echo ""

echo "=== is the prebuilt object in out/ newer than the source? ==="
if [ -f /work/out/fh1-trace/system_xthread.o ]; then
  stat -c '  out object: %y' /work/out/fh1-trace/system_xthread.o
fi
stat -c '  source    : %y' "$SDK/src/system/xthread.cpp"
echo "DONE"
