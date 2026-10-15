#!/bin/bash
# Exercise ONLY the per-level symbol gate against the objects the last build left
# behind, so the gate can be validated without paying for another 45-minute build.
#
# The gate previously matched `U fh1_call_probe`, which never matches because C++
# symbols are mangled (_Z15fh1_call_probejj).  It reported every level missing on a
# build that demonstrably contained the hooks -- a false negative, in the one place
# that BLOCKS a deploy.  So the gate gets a negative control first: it must report
# missing for a symbol nothing defines.
set -u
GUEST_OBJ=/work/.local/pinyon-shift/.local/generated/obj-aarch64
rc_levels=0
check_ref() {
  obj="$1"; sym="$2"; label="$3"
  if [ ! -f "$obj" ]; then
    echo "  [FAIL] $label: $obj missing"
    return 1
  fi
  if llvm-nm "$obj" 2>/dev/null | grep -q "$sym"; then
    echo "  [ok]   $label: $obj references $sym"
    return 0
  fi
  echo "  [FAIL] $label: $obj does NOT reference $sym"
  return 1
}
echo "=== what the symbol actually looks like ==="
llvm-nm "$GUEST_OBJ/pinyon_shift_recomp.15.o" 2>/dev/null | grep fh1_str_probe | sed 's/^/  /'
llvm-nm "$GUEST_OBJ/pinyon_shift_recomp.180.o" 2>/dev/null | grep fh1_call_probe | sed 's/^/  /'
echo
echo "=== negative control (must FAIL) ==="
if check_ref "$GUEST_OBJ/pinyon_shift_recomp.0.o" "fh1_no_such_symbol_zzz" "negative control"; then
  echo "  STOP: the check cannot fail -- every positive result from it is meaningless"
  exit 13
else
  echo "  [ok]   the check CAN fail"
fi
echo
echo "=== the real checks ==="
check_ref "$GUEST_OBJ/pinyon_shift_recomp.180.o" "fh1_call_probe" "level 0 (sub_82C06AD8)" || rc_levels=1
check_ref "$GUEST_OBJ/pinyon_shift_recomp.218.o" "fh1_call_probe" "level 1 (sub_824E2E48)" || rc_levels=1
check_ref "$GUEST_OBJ/pinyon_shift_recomp.8.o"   "fh1_call_probe" "level 2 (sub_82CFC5E0)" || rc_levels=1
check_ref "$GUEST_OBJ/pinyon_shift_recomp.15.o"  "fh1_str_probe" "str probe" || rc_levels=1
echo
echo "rc_levels=$rc_levels  (0 means all four hooks are really in the objects)"
exit $rc_levels