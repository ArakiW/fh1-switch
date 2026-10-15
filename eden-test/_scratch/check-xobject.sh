#!/bin/sh
# Negative control for the one-field change in the WAIT-in probe.
# The added field is the guest address of the waited-on object, so a waited handle
# can finally be compared with the guest addresses KeSetEvent is called on --
# the comparison that section 11 of the session notes wrongly attempted to make
# from the existing log (guest VA vs host `this` are not the same quantity).
set -u
SRC=/work/.local/pinyon-shift/.local/rexglue/src/system/xobject.cpp
OUT=/work/out/fh1-trace
mkdir -p "$OUT"

# rc=21 earlier was `command not found`: the compiler is not on PATH by default in
# this script.  Set it, do not assume it.
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export PATH="$DEVKITPRO/devkitA64/bin:$PATH"

NCDIR=$(dirname "$SRC")
NC="$NCDIR/nc-xobject-tmp.cpp"

echo "########## NEGATIVE CONTROL ##########"
sed 's/guest_object(),/guest_object() +,/' "$SRC" > "$NC"
if cmp -s "$SRC" "$NC"; then
  echo "NEGATIVE CONTROL INVALID: the sed changed nothing."; rm -f "$NC"; exit 22
fi
aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -c "$NC" \
  -D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft \
  -DFH1_CALL_CENSUS=1 -I"$NCDIR/../include" -I/work/.local/pinyon-shift/.local/rexglue/include \
  -o "$OUT/nc-xobject.o" 2>"$OUT/nc-xobject.err"
nrc=$?
if [ "$nrc" -eq 0 ]; then
  echo "NEGATIVE CONTROL FAILED: a broken file compiled cleanly."; rm -f "$NC"; exit 20
fi
if ! grep -q 'nc-xobject-tmp\.cpp.*error' "$OUT/nc-xobject.err"; then
  echo "NEGATIVE CONTROL INVALID: failed for an unrelated reason:"
  grep -m3 'error' "$OUT/nc-xobject.err" | sed 's/^/  /'
  rm -f "$NC"; exit 21
fi
echo "negative control correctly FAILED:"
grep -m2 'error' "$OUT/nc-xobject.err" | sed 's/^/  /'
rm -f "$NC"

echo
echo "########## POSITIVE ##########"
# Compile the REAL object the same way, so the check is not weaker than the build.
aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -c "$SRC" \
  -D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft \
  -DFH1_CALL_CENSUS=1 -I/work/.local/pinyon-shift/.local/rexglue/include \
  -o "$OUT/verify-xobject.o" 2>"$OUT/verify-xobject.err"
rc=$?
echo "xobject rc=$rc  object=$(stat -c%s "$OUT/verify-xobject.o" 2>/dev/null || echo none) B"
grep -m5 'error' "$OUT/verify-xobject.err" | sed 's/^/  /'
exit $rc
