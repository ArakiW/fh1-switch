#!/bin/bash
# sub_82A71250 makes 3 of the 10 NtAllocateVirtualMemory calls.  Read the WHOLE body:
# the question is where a 38-page grant turns into a 39-element walk.
set -u
GEN=/work/.local/pinyon-shift/.local/generated/default
f=$GEN/pinyon_shift_recomp.87.cpp
ln=$(grep -n 'DEFINE_REX_FUNC(sub_82A71250)' "$f" | cut -d: -f1)
end=$((ln+230))
echo "=== sub_82A71250 : recomp.87.cpp:$ln .. $end ==="
sed -n "${ln},${end}p" "$f" \
  | grep -E 'DEFINE_REX_FUNC|^\s*// |lwz|stw|addi r|cmpw|cmplw|bne|beq|bge|ble|blt|bgt|mulli|rlwinm|extsb' \
  | grep -vE '^\s*// (stwu|ld r|mr r|mtlr|mflr|stw r12|std r30|std r31|addi r1,)' \
  | head -70 | sed 's/^/  /'
