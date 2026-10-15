#!/bin/bash
# Rebuild the single touched guest TU, then relink and verify.
#
# Two builds are needed and they are separate:
#   1. build-all-aarch64.sh -- the guest's 233 recompiled TUs.  link-trace.sh does NOT
#      rebuild them, it only archives the prebuilt objects out of obj-aarch64.  Its
#      stale check is `[ .o -ot .cpp ]`, so touching exactly one .cpp rebuilds exactly
#      one TU -- pinyon_shift_recomp.15.cpp, the only file that defines sub_82CFC530,
#      which is where the STRPROBE hook went.
#   2. build-verify.sh -- recompiles the host TUs (including the ring buffer and its
#      heartbeat flush in fh1_switch_main_extdata.cpp) and relinks.
#
# Kept as a file: an inline `docker run ... bash -c "a && b"` has its quotes eaten by
# PowerShell, and a check that cannot be run reads as "the check passed".
set -u
echo "########## stage 1: guest objects (expect 1 stale, 232 ok) ##########"
bash /work/.local/pinyon-shift/.local/generated/build-all-aarch64.sh
rc1=$?
echo "stage 1 rc=$rc1"
if [ "$rc1" -ne 0 ]; then
  echo "STOP: the guest object build did not pass; not relinking."
  exit 10
fi
echo
echo "########## stage 2: host TUs + link + verification ##########"
bash /work/eden-test/build-verify.sh
rc2=$?
echo "stage 2 rc=$rc2"
echo
echo "########## STRPROBE must be in the artifact (content, not mtime) ##########"
if strings -a /work/out/fh1-trace/fh1-switch.nro 2>/dev/null | grep -q 'STRPROBE'; then
  echo "  OK   STRPROBE is present in the NRO"
else
  echo "  FAIL STRPROBE is NOT in the NRO -- the guest-side hook did not ship."
  echo "       Do not deploy; the run would report calls=0 and that would be a"
  echo "       statement about the hook, not about the guest."
  exit 11
fi
if strings -a /work/out/fh1-trace/fh1-switch.nro 2>/dev/null | grep -q 'fh1_str_probe'; then
  echo "  OK   fh1_str_probe symbol is present"
else
  echo "  WARN fh1_str_probe symbol not found as a string; it may still be a real"
  echo "       symbol (stripped name tables) -- the STRPROBE text check above is"
  echo "       the one that gates the deploy."
fi
echo
echo "########## per-level guest hooks must EXIST in the guest objects ##########"
# The string check above is NOT enough, and that gap cost a whole round.  A build
# reported STRPROBE present, the run printed "0 distinct call sites" for a level, and
# that level's guest-side hook was not in the binary at all.  The string lives in the
# HOST object; each level's hook lives in a different GUEST object.  So every guest
# object that is supposed to carry a hook must show the undefined reference.
#
# U fh1_call_probe = the call site exists and is waiting to be linked to the host
# definition.  A missing U means that level's guest-side edit is absent, its numbers
# would read 0, and that 0 would say nothing at all about the guest.
GUEST_OBJ=/work/.local/pinyon-shift/.local/generated/obj-aarch64
rc_levels=0
# MANGLED NAMES.  C++ symbols come out of llvm-nm as _Z13fh1_str_probePKjj, so a
# grep for `U fh1_str_probe` matches NOTHING and every level reports missing --
# a gate that fails when the thing is present is worse than no gate, because it
# blocks a good build.  The substring survives mangling, so match on the bare name.
# The `U ` is not required: mangled and (in an unstripped build) demangled output
# both contain the substring.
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
  echo "         the guest-side edit for this level did not ship; its numbers would"
  echo "         read 0 and that would say nothing about the guest."
  return 1
}
# Negative control FIRST.  A gate that cannot fail is not a gate: prove it reports
# missing for an object that genuinely does not carry the symbol, using a symbol
# name nothing in the tree defines.  If this line prints [ok], the check is broken
# and every [ok] below it is meaningless.
if check_ref "$GUEST_OBJ/pinyon_shift_recomp.0.o" "fh1_no_such_symbol_zzz" \
            "negative control (must FAIL)"; then
  echo "STOP: the per-level check cannot fail -- it would pass on anything."
  echo "      Fix the check before trusting any positive result from it."
  exit 13
else
  echo "  [ok]   the check CAN fail (negative control behaved correctly)"
fi
check_ref "$GUEST_OBJ/pinyon_shift_recomp.180.o" "fh1_call_probe" "level 0 (sub_82C06AD8)" || rc_levels=1
check_ref "$GUEST_OBJ/pinyon_shift_recomp.218.o" "fh1_call_probe" "level 1 (sub_824E2E48)" || rc_levels=1
check_ref "$GUEST_OBJ/pinyon_shift_recomp.8.o"   "fh1_call_probe" "level 2 (sub_82CFC5E0)" || rc_levels=1
if llvm-nm "$GUEST_OBJ/pinyon_shift_recomp.15.o" 2>/dev/null | grep -q "fh1_str_probe"; then
  echo "  [ok]   str probe  : recomp.15.o references fh1_str_probe"
else
  echo "  [FAIL] str probe  : recomp.15.o does NOT reference fh1_str_probe"
  rc_levels=1
fi
if [ "$rc_levels" -ne 0 ]; then
  echo "STOP: at least one guest-side hook is missing. Do not deploy."
  exit 12
fi
exit 0
