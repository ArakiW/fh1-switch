#!/bin/bash
# probe-xthread-symbols.sh -- settle whether the PREBUILT system_xthread.o
# really defines XThread::Reenter / XThread::SelfSuspend / IsReentryTraceEnabled.
#
# The linker says it does ("multiple definition ... first defined here" when a
# second TU also defined them), but a previous `nm | grep` reported zero.  One of
# the two is wrong; this prints nm's raw output and exit status so the
# disagreement is visible rather than assumed away.
set -u
O=/work/.local/pinyon-shift/.local/generated/sdk-obj/system_xthread.o

echo "=== file identity ==="
ls -l "$O"
file "$O" 2>/dev/null || true
echo "  magic: $(head -c 8 "$O" | od -An -c | tr -s ' ')"

echo ""
echo "=== nm, unfiltered counts ==="
aarch64-none-elf-nm "$O" > /tmp/nm.txt 2> /tmp/nm.err
echo "  rc=$?"
echo "  stdout lines: $(wc -l < /tmp/nm.txt)"
echo "  stderr:"
head -5 /tmp/nm.err | sed 's/^/    /'
echo "  defined symbols (uppercase type) : $(grep -cE '^[0-9a-f]+ [A-Z]' /tmp/nm.txt)"
echo "  undefined symbols (lowercase 'u') : $(grep -cE '^ +U ' /tmp/nm.txt)"

echo ""
echo "=== grep for the three, several ways ==="
for pat in Reenter SelfSuspend IsReentryTraceEnabled; do
  echo "  $pat:"
  echo "    plain      : $(grep -c "$pat" /tmp/nm.txt)"
  echo "    demangled  : $(aarch64-none-elf-nm -C "$O" 2>/dev/null | grep -c "$pat")"
  echo "    raw mangled: $(aarch64-none-elf-nm "$O" 2>/dev/null | grep -cE 'Reenter|SelfSuspend|ReentryTrace')"
done

echo ""
echo "=== the actual symbol table entries for XThread, defined only ==="
aarch64-none-elf-nm -C --defined-only "$O" 2>/dev/null | grep -E 'XThread::(Reenter|SelfSuspend|Resume|Suspend|SetThreadName)|IsReentryTraceEnabled' | head -10

echo ""
echo "=== and the corresponding lines in the ACTUAL xthread.cpp source ==="
grep -nE 'REX_PLATFORM_(WIN32|LINUX|SWITCH)|^uint32_t XThread::SelfSuspend|^void XThread::Reenter|^bool IsReentryTraceEnabled' \
  /work/.local/pinyon-shift/.local/rexglue/src/system/xthread.cpp | head -20
