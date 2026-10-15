#!/bin/bash
# Is the call-census hook actually in the RUNNING artifact?
#
# `all_indirect=0` is uninterpretable on its own: it is consistent both with "the guest
# made no indirect calls" and with "my hook is not in the code that ran".  Those need
# different responses, so the hook's presence has to be established separately.
#
# The PCH is a real risk here: pinyon_shift_pch.h is force-included, and if any
# translation unit is served from a precompiled header built before the edit, that TU
# silently keeps the old macro.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"
OUT=/work/out/fh1-trace
ELF="$OUT/fh1-switch.elf"

for t in aarch64-none-elf-nm aarch64-none-elf-strings; do
  command -v "$t" >/dev/null 2>&1 || { echo "TOOL FAILED: $t not on PATH"; exit 1; }
done
echo "tools ok"
echo ""

echo "=== strings unique to the census, must be in the ELF ==="
tot=$(aarch64-none-elf-strings "$ELF" 2>/dev/null | wc -l)
echo "  total strings in ELF: $tot"
for s in "CALL-CENSUS all_indirect" "fh1_call_census.log" "watched_total=" \
         "sub_82A74820 dispatch primitive" "sub_82A746F8 drainer thread entry"; do
  c=$(aarch64-none-elf-strings "$ELF" 2>/dev/null | grep -cF "$s")
  [ "$c" -gt 0 ] && echo "  PRESENT($c)  $s" || echo "  ABSENT       $s   <-- MISSING"
done
echo ""

echo "=== g_all_indirect / g_hits symbols ==="
aarch64-none-elf-nm -C "$ELF" 2>/dev/null | grep -i 'fh1_watch' | head -12
echo ""
echo "=== fh1_watch::Count referenced anywhere? (a noinline copy would show) ==="
aarch64-none-elf-nm -C "$ELF" 2>/dev/null | grep -ci 'fh1_watch' || echo 0
echo ""

echo "=== NEGATIVE CONTROL ==="
c=$(aarch64-none-elf-strings "$ELF" 2>/dev/null | grep -cF 'CANARY_STRING_THAT_MUST_NOT_EXIST_QRS')
[ "$c" -eq 0 ] && echo "  canary correctly absent" || echo "  CONTROL FAILED"
echo ""

echo "=== how many recomp TUs does the build compile, and is a PCH used? ==="
grep -nE 'pinyon_shift_pch|\.gch|include.*pch' /work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh | head -10
echo ""
echo "=== does any recomp .cpp #include the pch directly? ==="
grep -l 'pinyon_shift_pch.h' /work/.local/pinyon-shift/.local/generated/default/*.cpp 2>/dev/null | wc -l
echo ""
echo "=== is REX_CALL_INDIRECT_FUNC referenced by a recomp TU at all? (count) ==="
grep -c 'REX_CALL_INDIRECT_FUNC' /work/.local/pinyon-shift/.local/generated/default/pinyon_shift_recomp.72.cpp
echo "=== is it referenced anywhere in the generated tree? ==="
grep -rl 'REX_CALL_INDIRECT_FUNC' /work/.local/pinyon-shift/.local/generated/default/*.cpp 2>/dev/null | wc -l
