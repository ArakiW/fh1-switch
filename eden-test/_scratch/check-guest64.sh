#!/bin/bash
# Compile ONLY the one guest TU that carries the probe, with the real build's flags.
#
# Why this file exists: the previous attempt to check the guest side hand-rolled the
# -I list and failed three ways (no compiler on PATH -> 127, missing fmt/format.h,
# missing rex/ppc.h).  Each failure was my approximation, not the code.  So instead of
# approximating again, SOURCE the real script's own variable definitions and reuse its
# compile_one().
#
# It also must not be `set -u`-hostile: build-all-aarch64.sh ends with a pipeline whose
# exit status is that of a trailing echo, so we do not call it whole.
set -u
SRCGEN=/work/.local/pinyon-shift/.local/generated
GEN=$SRCGEN/default
OBJ=$SRCGEN/obj-aarch64
SDK=/work/.local/pinyon-shift/.local/rexglue

export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export PATH="$DEVKITPRO/devkitA64/bin:$PATH"
mkdir -p "$OBJ"

# Pull the real INC, GEN, SDK, OBJ out of the real script without running it.
INC=$(sed -n '/^INC="/,/^$/p' "$SRCGEN/build-all-aarch64.sh")
eval "$(printf '%s\n' "$INC" | sed '1s/^INC="/INC="/')"

echo "INC head: ${INC:0:90}..."
echo

echo "########## NEGATIVE CONTROL (guest) ##########"
NCDIR=$GEN
NC="$NCDIR/nc-recomp64-tmp.cpp"
# Break the probe CALL, which is in the file we are compiling.  One sed, then assert it
# actually changed something: a no-op sed yields an identical copy that compiles
# cleanly, which is an INVALID control rather than a pass.
sed 's/fh1_cbcc58_probe(0u, ctx.r1.u32,/fh1_cbcc58_probe(0u, ctx.r1.u32 +,/' \
    "$GEN/pinyon_shift_recomp.64.cpp" > "$NC"
if cmp -s "$GEN/pinyon_shift_recomp.64.cpp" "$NC"; then
  echo "NEGATIVE CONTROL INVALID: the sed changed nothing."; rm -f "$NC"; exit 22
fi
aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -c "$NC" $INC -o "$OBJ/nc64.o" 2>"$OBJ/nc64.err"
nrc=$?
NCERR="$OBJ/nc64.err"
if [ "$nrc" -eq 0 ]; then
  echo "NEGATIVE CONTROL FAILED: a broken file compiled cleanly."; rm -f "$NC"; exit 20
fi
if ! grep -q 'nc-recomp64-tmp\.cpp.*error' "$NCERR"; then
  echo "NEGATIVE CONTROL INVALID: failed for an unrelated reason:"
  grep -m3 'error' "$NCERR" | sed 's/^/  /'
  rm -f "$NC"; exit 21
fi
echo "guest negative control correctly FAILED:"
grep -m2 'error' "$NCERR" | sed 's/^/  /'
rm -f "$NC"

echo
echo "########## POSITIVE: real recomp.64 ##########"
aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -c "$GEN/pinyon_shift_recomp.64.cpp" $INC \
  -o "$OBJ/verify64.o" 2>"$OBJ/verify64.err"
rc=$?
echo "GUEST recomp.64 rc=$rc  object=$(stat -c%s "$OBJ/verify64.o" 2>/dev/null || echo none) B"
grep -m5 'error' "$OBJ/verify64.err" | sed 's/^/  /'
exit $rc