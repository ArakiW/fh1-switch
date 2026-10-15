#!/bin/bash
# Where does REX_CALL_INDIRECT_FUNC resolve a guest address to a host function?
# That is the only path by which a zero-direct-caller DEFINE_REX_FUNC can be entered,
# so it is the only place worth a counter.
set -u
GEN=/work/.local/pinyon-shift/.local/generated/default
SDK=/work/.local/pinyon-shift/.local/rexglue

echo "=== the macro definition ==="
grep -rn 'define REX_CALL_INDIRECT_FUNC' "$GEN" | head -5
echo ""
echo "=== where the template emits it ==="
grep -rn 'CALL_INDIRECT' "$SDK/resources/templates/codegen/"*.inja | head -10
echo ""
echo "=== FunctionDispatcher::GetFunction / thunk resolution ==="
grep -n 'GetFunction\|AllocateThunk\|ExecuteTrap\|::Execute' "$SDK/src/system/function_dispatcher.cpp" | head -30
echo ""
echo "=== how many lines is function_dispatcher.cpp ==="
wc -l "$SDK/src/system/function_dispatcher.cpp"
echo ""
echo "=== a generated indirect call site, to see the exact shape ==="
grep -n 'REX_CALL_INDIRECT_FUNC' "$GEN/pinyon_shift_recomp.72.cpp" | head -3
