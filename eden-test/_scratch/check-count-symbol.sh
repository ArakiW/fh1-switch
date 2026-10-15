#!/bin/bash
# One recomp TU plus the symbol-presence check on the object, with the toolchain on PATH.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"
O=/work/out/fh1-trace/syntaxcheck-pinyon_shift_recomp.72

bash /work/eden-test/syntax-check-one.sh \
  /work/.local/pinyon-shift/.local/generated/default/pinyon_shift_recomp.72.cpp \
  -DFH1_CALL_CENSUS=1 >/dev/null 2>&1
rc=$?
err=$O.err
n=$(grep -c 'error:' "$err" 2>/dev/null || true)
echo "recomp.72 rc=$rc error_lines=$n object=$(stat -c%s $O.o 2>/dev/null || echo 0)B"
[ "$n" != "0" ] && grep 'error:' "$err" | head -6 | sed 's/^/    /'

echo ""
echo "=== is fh1_watch::Count a defined symbol in the OBJECT? (presence canary) ==="
aarch64-none-elf-nm -C "$O.o" 2>/dev/null | grep -i 'fh1_watch' | head -8 || echo "  NONE"
echo ""
echo "=== and is it UNDEFINED (i.e. resolved at link time) vs defined here? ==="
aarch64-none-elf-nm -C "$O.o" 2>/dev/null | grep -i 'fh1_watch::Count' || echo "  Count not found as a symbol"
echo ""
echo "=== negative control: a symbol that must NOT exist ==="
aarch64-none-elf-nm -C "$O.o" 2>/dev/null | grep -ci 'fh1_watch::CanaryThatDoesNotExist' || echo 0
