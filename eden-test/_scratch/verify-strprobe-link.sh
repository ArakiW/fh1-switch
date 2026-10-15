#!/bin/bash
# Did the guest-side call to fh1_str_probe actually get compiled into the guest object?
#
# Why this needs its own check: the string "STRPROBE" lives in the HOST translation
# unit (the ring buffer and its format strings), so finding it in the NRO proves only
# that the host side rebuilt.  It says nothing about the other half -- whether
# pinyon_shift_recomp.15.o, the one guest TU that defines sub_82CFC530, carries an
# UNDEFINED reference to fh1_str_probe.  That is the only evidence that the guest is
# actually calling the hook, and it is exactly the check build-verify.sh's `nm` line
# is supposed to make and currently cannot (it reports CHECKER BROKEN).
#
# Undefined-reference semantics: the guest objects are archived and linked into the
# same NRO as the host object that DEFINES fh1_str_probe.  So in the guest object the
# symbol must appear as `U`, and in the final NRO as a defined `T`.  Both are printed.
#
# Positive control: a symbol every guest TU genuinely references (the REX dispatch
# helper) must also show up as `U`.  If the control is missing, nm is not working on
# these objects and the STRPROBE result below means nothing.
set -u
OBJ=/work/.local/pinyon-shift/.local/generated/obj-aarch64
G15="$OBJ/pinyon_shift_recomp.15.o"
NRO=/work/out/fh1-trace/fh1-switch.nro

echo "=== the object we touched ==="
ls -l "$G15" "$OBJ/pinyon_shift_recomp.14.o" 2>/dev/null | sed 's/^/  /'
echo "  (recomp.15 must be NEWER than recomp.14 -- that is the single-TU rebuild)"
echo

echo "=== positive control: a symbol every guest TU references ==="
ctl=$(llvm-nm "$G15" 2>/dev/null | grep -c ' U ')
echo "  undefined-symbol lines in recomp.15.o: $ctl"
if [ "$ctl" -lt 1 ]; then
  echo "  CONTROL FAILED: nm reports no undefined symbols at all, so it is not"
  echo "  reading these objects. Nothing below can be trusted."
  exit 1
fi
echo "  CONTROL OK"
echo

echo "=== is fh1_str_probe referenced by the guest object? ==="
hit=$(llvm-nm "$G15" 2>/dev/null | grep -i 'fh1_str_probe')
if [ -z "$hit" ]; then
  echo "  *** ABSENT: recomp.15.o does NOT reference fh1_str_probe."
  echo "      The guest-side hook did not ship. Do NOT deploy -- a run would"
  echo "      report STRPROBE calls=0 and that would be a statement about the"
  echo "      hook, not about the guest."
  exit 2
fi
echo "  found:"
echo "$hit" | sed 's/^/    /'
echo
echo "  OK: the recompiled guest function really does call the host hook."
echo

echo "=== and is it DEFINED in the final artifact? (U in the object, T in the NRO) ==="
llvm-nm "$NRO" 2>/dev/null | grep -i 'fh1_str_probe' | sed 's/^/    /' || true
if llvm-nm "$NRO" 2>/dev/null | grep -qi 'T .*fh1_str_probe'; then
  echo "  OK: defined in the NRO -- the link resolved it."
else
  echo "  WARN not found as a defined symbol in the NRO. The call can still be"
  echo "       correct if the NRO is stripped of the name table; the object-level"
  echo "       reference above is the load-bearing check."
fi
