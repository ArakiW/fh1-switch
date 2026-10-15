#!/bin/bash
# Single-TU check for the POST-CREATION handle traces added to
# xboxkrnl_threading.cpp.  Deliberately checks the file that was actually edited --
# an earlier run of this check was pointed at kernel_state.cpp, which is a different
# file entirely, and "KS TU CHECK PASS" said nothing about the change.
set -u
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export PATH="$DEVKITPRO/devkitA64/bin:$PATH"
SCRIPT=/work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh
SDK=/work/.local/pinyon-shift/.local/rexglue
GEN=/work/.local/pinyon-shift/.local/generated
TMP=/tmp/thr-check
rm -rf "$TMP"; mkdir -p "$TMP"

SDK_INC=$(sed -n '/^SDK_INC="/,/libavutil"$/p' "$SCRIPT" |
          sed '1s/^SDK_INC="//; $s/"[[:space:]]*$//' | tr '\n' ' ')
eval "set -- $SDK_INC"
[ "$#" -ge 20 ] || { echo "FAIL: SDK_INC expanded to $# args"; exit 1; }
echo "SDK_INC -> $# args"

TARGET="$SDK/src/kernel/xboxkrnl/xboxkrnl_threading.cpp"
echo ""
echo "=== xboxkrnl_threading.cpp ==="
if aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -fdata-sections -ffunction-sections \
     -c "$TARGET" "$@" -o "$TMP/thr.o" 2>"$TMP/thr.err"; then
  echo "  OK  $(stat -c%s "$TMP/thr.o") B   err=$(wc -c < "$TMP/thr.err") B"
  if [ -s "$TMP/thr.err" ]; then
    echo "  (stderr not empty despite -w:)"
    head -5 "$TMP/thr.err" | sed 's/^/    /'
  fi
else
  echo "  FAILED"
  grep -m10 'error:' "$TMP/thr.err" | sed 's/^/    /'
  exit 1
fi

echo ""
echo "=== both new traces are really in the object ==="
MISSING=0
for s in 'NtCreateEvent: MADE handle=' 'NtCreateSemaphore: MADE handle='; do
  if aarch64-none-elf-strings "$TMP/thr.o" | grep -qF "$s"; then
    echo "  present: \"$s\""
  else
    echo "  *** ABSENT: \"$s\" ***"
    MISSING=1
  fi
done
# and the pre-creation probes must still be there: removing them would change
# existing diagnostics, so a missing one is a regression, not a win
for s in 'NtCreateEvent: from lr=' 'NtCreateSemaphore: from lr='; do
  if aarch64-none-elf-strings "$TMP/thr.o" | grep -qF "$s"; then
    echo "  still present: \"$s\""
  else
    echo "  *** REGRESSION, pre-creation probe gone: \"$s\" ***"
    MISSING=1
  fi
done

echo ""
if [ "$MISSING" -eq 0 ]; then echo "THREADING TU CHECK PASS"; else echo "THREADING TU CHECK FAIL"; exit 1; fi
